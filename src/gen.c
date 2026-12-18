/* The generator: checked nodes to mcc's IR, one function at a time; mcc optimises each (opt_run: SSA, inlining,
   value numbering, loops, vectors) and writes its machine code into the object (arm64_gen, which hands x86-64 to
   x64_gen). Every variable lives in a stack slot here; opt_run makes SSA values of them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ml.h"
#include "cc.h"


static Obj *O;
static Func *F;
static Fn *cur;
static u32 brk_blk, cont_blk;
static int gpu_used; /* the program calls the CUDA run time */
static int dev_gen;  /* the IR being made is for the device */
static u32 cur_env;  /* a closure's code: its env parameter, the addresses of what it captured */
static u32 sret; /* a function returning a record: the address it is to be written to, its hidden first parameter */

static int ity(Ty *t)
{
    switch (t->k) {
    case K_VOID: return IT_VOID;
    case K_FLT: return t->sz == 4 ? IT_F32 : IT_F64;
    case K_PTR: case K_ARR: case K_REC: case K_FN: return IT_I64; /* (an array or a record: its address) */
    default: return t->sz == 8 ? IT_I64 : IT_I32;
    }
}

static int mem_kind(Ty *t)
{
    switch (t->k) {
    case K_FLT: return t->sz == 4 ? M_F32 : M_F64;
    case K_PTR: case K_FN: return M_64;
    case K_INT: return t->sz == 1 ? M_8S : t->sz == 2 ? M_16S : t->sz == 4 ? M_32 : M_64;
    case K_UINT: return t->sz == 1 ? M_8U : t->sz == 2 ? M_16U : t->sz == 4 ? M_32 : M_64;
    }
    die("internal: a load of %d", t->k);
    return 0;
}

static const char *head(Node *n)
{
    return n->k == N_LIST && n->n && n->kid[0]->k == N_SYM ? intern_str(n->kid[0]->sym) : 0;
}

static int is(const char *h, const char *s)
{
    return h && strcmp(h, s) == 0;
}

static Ty *decay(Ty *t)
{
    return t->k == K_ARR ? ty_ptr(t->b) : t;
}

/* a value of an 8- or 16-bit type is kept sign- or zero-extended in 32 bits */
static u32 norm(u32 v, Ty *t)
{
    if (!ty_isint(t) || t->sz > 2)
        return v;
    return ir_ins(F, t->sz == 1 ? (t->k == K_INT ? OP_SEXT8 : OP_ZEXT8) : (t->k == K_INT ? OP_SEXT16 : OP_ZEXT16), IT_I32, v, 0);
}

static u32 new_slot(Ty *t);
static u32 fn_sym(Fn *f);
static void store(u32 addr, Ty *t, u32 v);

/* a slice made in a new slot: {p n} */
static u32 mk_slice(Ty *st, u32 p, u32 n)
{
    u32 a = ir_slot_addr(F, new_slot(st), 0);
    store(a, st->fty[0], p);
    store(ir_ins(F, OP_ADD, IT_I64, a, ir_const(F, IT_I64, 8)), t_i64, n);
    return a;
}

static u32 conv(u32 v, Ty *from, Ty *to)
{
    int fi, ti;
    u64 c;
    if (to->slice && from->k == K_ARR) /* an array becomes a slice of all of it */
        return mk_slice(to, v, ir_const(F, IT_I64, from->n));
    if (from->slice && to->k == K_PTR) /* text as a *u8: its p */
        return ir_load(F, IT_I64, M_64, v);
    if (from->lam && to->k == K_FN) { /* a lambda's copy for to's parameters (the checker made it) */
        Fn *g = from->lamfn;
        if (to->nf && memcmp(g->pty, to->fty, to->nf * sizeof(Ty *)) != 0)
            for (g = g->inst; g && memcmp(g->pty, to->fty, to->nf * sizeof(Ty *)) != 0; g = g->inst_next)
                ;
        if (!g)
            die("internal: no copy of a lambda for %u parameters", to->nf);
        return ir_addr(F, fn_sym(g), 0);
    }
    from = decay(from);
    if (to->k == K_VOID)
        return 0;
    if (from == to)
        return v;
    fi = ity(from);
    ti = ity(to);
    if (to->k == K_FLT) {
        if (from->k == K_FLT)
            return fi == ti ? v : ir_ins(F, ti == IT_F64 ? OP_FEXT : OP_FTRUNC, ti, v, 0);
        if (ir_is_const(F, v, &c))
            return ir_fconst(F, ti, from->k == K_INT ? (double)(fi == IT_I32 ? (i64)(i32)c : (i64)c) : (double)c);
        return ir_ins(F, from->k == K_INT ? OP_SITOF : OP_UITOF, ti, v, 0);
    }
    if (from->k == K_FLT)
        return norm(ir_ins(F, to->k == K_INT ? OP_FTOSI : OP_FTOUI, ti, v, 0), to);
    if (fi == IT_I32 && ti == IT_I64)
        v = ir_ins(F, from->k == K_INT ? OP_SEXT32 : OP_ZEXT32, IT_I64, v, 0);
    else if (fi == IT_I64 && ti == IT_I32)
        v = ir_ins(F, OP_TRUNC, IT_I32, v, 0);
    /* to 8 or 16 bits: unless every value of 'from' is one of 'to' */
    if (ty_isint(to) && to->sz <= 2 && !(from->k == to->k && from->sz <= to->sz) &&
        !(from->k == K_UINT && to->k == K_INT && from->sz < to->sz))
        v = norm(v, to);
    return v;
}

static u32 zero(Ty *t)
{
    return t->k == K_FLT ? ir_fconst(F, ity(t), 0.0) : ir_const(F, ity(t), 0);
}

static u32 truth(u32 v, Ty *t)
{
    t = decay(t);
    if (t->k == K_FLT)
        return ir_ins(F, OP_FNE, IT_I32, v, zero(t));
    return ir_ins(F, OP_NE, IT_I32, v, zero(t));
}

static u32 new_slot(Ty *t)
{
    u64 sz = ty_size(t);
    u32 al = ty_align(t);
    if (al > 8)
        al = 8;
    if (sz >= 16 && (t->k == K_ARR || t->k == K_REC))
        al = 16;
    return ir_new_slot(F, sz, al);
}

static u32 str_sym(Node *n)
{
    u64 off = obj_reserve(O, SEC_CONST, n->n + 1, 1);
    u32 s;
    buf_put(&O->sec[SEC_CONST], n->s, n->n + 1);
    s = obj_add_sym(O, 0, SEC_CONST, off, 0);
    O->syms[s].dsize = n->n + 1;
    return s;
}

static u32 var_addr(Var *v)
{
    if (v->cap)
        return ir_load(F, IT_I64, M_64, v->capi ? ir_ins(F, OP_ADD, IT_I64, cur_env, ir_const(F, IT_I64, 8 * v->capi)) : cur_env);
    if (v->boxed)
        return ir_load(F, IT_I64, M_64, ir_slot_addr(F, v->slot, 0));
    return v->global ? ir_addr(F, v->sym, 0) : ir_slot_addr(F, v->slot, 0);
}

static Fn *libc_fn(const char *name);
static u32 fn_sym(Fn *f);

/* calloc(1, n): a box, an escaping lambda's env */
static u32 heap(u64 n)
{
    u32 a[2];
    a[0] = ir_const(F, IT_I64, 1);
    a[1] = ir_const(F, IT_I64, (i64)n);
    return ir_call(F, IT_I64, ir_addr(F, fn_sym(libc_fn("calloc")), 0), a, 2, 0xffffffffU, 0);
}

static u32 gen(Node *n);
static u32 gen_special(u32 k);
static u32 csym(const char *name);
static u32 gen_barrier(void);
static void gen_launch(Node *n);
static u32 gen_xadd(Node *n);
static u32 gen_asm(Node *n);
static u32 gen_gm(Node *n);

/* an index of a slice or an array (when ends): a literal below 0 counts from the end, len-k */
static u32 from_end(Node *i, u32 len, int ends)
{
    if (ends && i->k == N_INT && (i64)i->i < 0)
        return ir_ins(F, OP_ADD, IT_I64, len, ir_const(F, IT_I64, (i64)i->i));
    return conv(gen(i), i->ty, t_i64);
}

/* -g: idx below len, or "file:line:col: index i is not below n" on stderr and abort() (a debugger stops there) */
static void bounds(Node *n, u32 idx, u32 len)
{
    u32 ok = ir_new_block(F), bad = ir_new_block(F), a[4];
    char msg[300];
    Node s;
    ir_br(F, ir_ins(F, OP_ULT, IT_I32, idx, len), ok, bad);
    F->cur = bad;
    sprintf(msg, "%.200s:%lu:%lu: index %%ld is not below %%ld\n", n->file < ml_nfiles ? ml_files[n->file] : "?",
            (unsigned long)n->line, (unsigned long)n->col);
    memset(&s, 0, sizeof s);
    s.s = msg;
    s.n = (u32)strlen(msg);
    a[0] = ir_const(F, IT_I64, 0);
    ir_call(F, IT_I32, ir_addr(F, csym("fflush"), 0), a, 1, 1, 0); /* (what was printed first, out first) */
    a[0] = ir_const(F, IT_I32, 2);
    a[1] = ir_addr(F, str_sym(&s), 0);
    a[2] = idx;
    a[3] = len;
    ir_call(F, IT_I32, ir_addr(F, csym("dprintf"), 0), a, 4, 2, 0);
    ir_call(F, IT_VOID, ir_addr(F, csym("abort"), 0), a, 0, 0, 0);
    ir_jmp(F, ok);
    F->cur = ok;
}

/* the address of an assignable place; its type */
static u32 lv_addr(Node *n, Ty **t)
{
    const char *h = head(n);
    if (n->k == N_SYM) {
        *t = n->var->ty;
        return var_addr(n->var);
    }
    if (is(h, ":") && n->var) {
        *t = n->var->ty;
        return var_addr(n->var);
    }
    if (is(h, "*")) {
        *t = decay(n->kid[1]->ty)->b;
        return gen(n->kid[1]);
    }
    if (is(h, ".")) {
        Node *e = n->kid[1];
        Ty *rt = e->ty->k == K_PTR ? e->ty->b : e->ty;
        u32 base = gen(e); /* (a record's value is its address; a pointer's, where it points) */
        *t = rt->fty[n->i];
        return rt->foff[n->i] ? ir_ins(F, OP_ADD, IT_I64, base, ir_const(F, IT_I64, rt->foff[n->i])) : base;
    }
    if (is(h, "[]")) {
        Node *a = n->kid[1], *i = n->kid[2];
        u32 base = gen(a), idx;
        u64 esz = ty_size(decay(a->ty)->b);
        if (i->k == N_INT && (i64)i->i < 0 && (a->ty->slice || node_aty(a)->k == K_ARR)) /* s[-1]: the last */
            idx = from_end(i, a->ty->slice ? ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, base, ir_const(F, IT_I64, 8)))
                                           : ir_const(F, IT_I64, node_aty(a)->n), 1);
        else
            idx = conv(gen(i), i->ty, t_i64);
        if (opt_debug && !dev_gen && (a->ty->slice || node_aty(a)->k == K_ARR)) /* -g: the index checked */
            bounds(n, idx, a->ty->slice ? ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, base, ir_const(F, IT_I64, 8)))
                                        : ir_const(F, IT_I64, node_aty(a)->n));
        if (a->ty->slice)
            base = ir_load(F, IT_I64, M_64, base);
        *t = decay(a->ty)->b;
        return ir_ins(F, OP_ADD, IT_I64, base, ir_ins(F, OP_MUL, IT_I64, idx, ir_const(F, IT_I64, esz)));
    }
    die("internal: not a place");
    return 0;
}

/* a block copy or clear (OP_MEMCPY, OP_MEMZERO) of t's bytes */
static void block(int op, u32 dst, u32 src, Ty *t)
{
    u32 m = ir_raw(F, op, IT_VOID, dst, src);
    u32 al = ty_align(t);
    F->ins[m].c = (u32)ty_size(t);
    F->ins[m].mem = (u8)(al > 16 ? 16 : al);
    if (F->cur)
        ir_append(F, F->cur, m);
}

static u32 load(u32 addr, Ty *t)
{
    if (t->k == K_ARR || t->k == K_REC)
        return addr;
    return ir_load(F, ity(t), mem_kind(t), addr);
}

static void store(u32 addr, Ty *t, u32 v)
{
    if (t->k == K_REC || t->k == K_ARR)
        block(OP_MEMCPY, addr, v, t);
    else
        ir_store(F, mem_kind(t), addr, v);
}

static void clear(u32 addr, Ty *t)
{
    if (t->k == K_REC || t->k == K_ARR)
        block(OP_MEMZERO, addr, 0, t);
    else
        ir_store(F, mem_kind(t), addr, t->k == K_FLT ? ir_fconst(F, ity(t), 0.0) : ir_const(F, ity(t), 0));
}

/* a op b, both already of type t (or a pointer and an i64 for + and -) */
static u32 arith(const char *op, u32 a, u32 b, Ty *t)
{
    int it = ity(t), fl = t->k == K_FLT, un = t->k == K_UINT, o;
    switch (op[0]) {
    case '+': o = fl ? OP_FADD : OP_ADD; break;
    case '-': o = fl ? OP_FSUB : OP_SUB; break;
    case '*': o = fl ? OP_FMUL : OP_MUL; break;
    case '/': o = fl ? OP_FDIV : un ? OP_UDIV : OP_SDIV; break;
    case '%': o = un ? OP_UREM : OP_SREM; break;
    case '&': o = OP_AND; break;
    case '|': o = OP_OR; break;
    case '^': o = OP_XOR; break;
    case '<': o = OP_SHL; break;
    default: o = un ? OP_SHR : OP_SAR; break;
    }
    return norm(ir_ins(F, o, it, a, b), t);
}

/* pointer + integer (scaled), pointer - integer, pointer - pointer */
static u32 ptr_arith(const char *op, u32 a, Ty *ta, u32 b, Ty *tb, Ty *res)
{
    ta = decay(ta);
    tb = decay(tb);
    if (ta->k == K_PTR && tb->k == K_PTR) {
        u64 sz = ty_size(ta->b);
        u32 d = ir_ins(F, OP_SUB, IT_I64, a, b);
        return sz > 1 ? ir_ins(F, OP_SDIV, IT_I64, d, ir_const(F, IT_I64, sz)) : d;
    }
    if (tb->k == K_PTR) { /* i + p */
        u32 x = a;
        Ty *tx = ta;
        a = b;
        ta = tb;
        b = x;
        tb = tx;
    }
    b = ir_ins(F, OP_MUL, IT_I64, conv(b, tb, t_i64), ir_const(F, IT_I64, ty_size(ta->b)));
    (void)res;
    return ir_ins(F, op[0] == '+' ? OP_ADD : OP_SUB, IT_I64, a, b);
}

static u32 compare(const char *op, Node *x, Node *y)
{
    Ty *t = decay(ty_unify(x->ty, x->lit, y->ty, y->lit));
    u32 a = conv(gen(x), x->ty, t), b = conv(gen(y), y->ty, t);
    int fl = t->k == K_FLT, sg = t->k == K_INT, o;
    if (op[0] == '=')
        o = fl ? OP_FEQ : OP_EQ;
    else if (op[0] == '!')
        o = fl ? OP_FNE : OP_NE;
    else if (op[0] == '<')
        o = op[1] ? (fl ? OP_FLE : sg ? OP_SLE : OP_ULE) : (fl ? OP_FLT : sg ? OP_SLT : OP_ULT);
    else
        o = op[1] ? (fl ? OP_FGE : sg ? OP_SGE : OP_UGE) : (fl ? OP_FGT : sg ? OP_SGT : OP_UGT);
    return ir_ins(F, o, IT_I32, a, b);
}

/* the arms of && and ||, and of ?, put their values in a slot; opt_run makes it a phi */
static u32 logic(Node *n, int is_and)
{
    u32 s = ir_new_slot(F, 4, 4), done = ir_new_block(F), k;
    store(ir_slot_addr(F, s, 0), t_i32, ir_const(F, IT_I32, is_and ? 0 : 1));
    for (k = 1; k < n->n; k++) {
        u32 v = truth(gen(n->kid[k]), n->kid[k]->ty);
        if (k + 1 < n->n) {
            u32 next = ir_new_block(F);
            if (is_and)
                ir_br(F, v, next, done);
            else
                ir_br(F, v, done, next);
            F->cur = next;
        } else {
            store(ir_slot_addr(F, s, 0), t_i32, v);
            ir_jmp(F, done);
        }
    }
    F->cur = done;
    return load(ir_slot_addr(F, s, 0), t_i32);
}

static u32 gen_if(Node *n)
{
    u32 na = n->n - 1, k, done = ir_new_block(F), s = 0;
    int val = n->ty->k != K_VOID;
    if (val)
        s = new_slot(n->ty);
    for (k = 1; k + 1 < n->n; k += 2) {
        u32 yes = ir_new_block(F), no = ir_new_block(F), v;
        ir_br(F, truth(gen(n->kid[k]), n->kid[k]->ty), yes, no);
        F->cur = yes;
        v = gen(n->kid[k + 1]);
        if (val && F->cur)
            store(ir_slot_addr(F, s, 0), n->ty, conv(v, n->kid[k + 1]->ty, n->ty));
        ir_jmp(F, done);
        F->cur = no;
    }
    if (na % 2 == 1) {
        u32 v = gen(n->kid[na]);
        if (val && F->cur)
            store(ir_slot_addr(F, s, 0), n->ty, conv(v, n->kid[na]->ty, n->ty));
    }
    ir_jmp(F, done);
    F->cur = done;
    return val ? load(ir_slot_addr(F, s, 0), n->ty) : 0;
}

/* @ x s body: x each element of the array or slice s */
static void gen_each(Node *n)
{
    u32 sb = brk_blk, sc = cont_blk, k;
    u32 body = ir_new_block(F), step = ir_new_block(F), exit_ = ir_new_block(F);
    Node *s = n->kid[2];
    Var *xv = n->kid[1]->var;
    Ty *st = node_aty(s), *et = st->b;
    u32 ps = ir_new_slot(F, 8, 8), ns = ir_new_slot(F, 8, 8), is_ = ir_new_slot(F, 8, 8), a = gen(s), p, i;
    if (st->slice) {
        store(ir_slot_addr(F, ns, 0), t_i64, ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, a, ir_const(F, IT_I64, 8))));
        a = ir_load(F, IT_I64, M_64, a);
    } else
        store(ir_slot_addr(F, ns, 0), t_i64, ir_const(F, IT_I64, st->n));
    store(ir_slot_addr(F, ps, 0), t_i64, a);
    store(ir_slot_addr(F, is_, 0), t_i64, ir_const(F, IT_I64, 0));
    ir_br(F, ir_ins(F, OP_SLT, IT_I32, ir_const(F, IT_I64, 0), load(ir_slot_addr(F, ns, 0), t_i64)), body, exit_);
    F->cur = body; /* (rotated, as gen_loop's) */
    i = load(ir_slot_addr(F, is_, 0), t_i64);
    p = ir_ins(F, OP_ADD, IT_I64, load(ir_slot_addr(F, ps, 0), t_i64),
               ir_ins(F, OP_MUL, IT_I64, i, ir_const(F, IT_I64, ty_size(et))));
    store(var_addr(xv), xv->ty, conv(load(p, et), et, xv->ty));
    brk_blk = exit_;
    cont_blk = step;
    for (k = 3; k < n->n; k++)
        gen(n->kid[k]);
    ir_jmp(F, step);
    F->cur = step;
    i = ir_ins(F, OP_ADD, IT_I64, load(ir_slot_addr(F, is_, 0), t_i64), ir_const(F, IT_I64, 1));
    store(ir_slot_addr(F, is_, 0), t_i64, i);
    ir_br(F, ir_ins(F, OP_SLT, IT_I32, i, load(ir_slot_addr(F, ns, 0), t_i64)), body, exit_);
    F->cur = exit_;
    brk_blk = sb;
    cont_blk = sc;
}

/* a loop's test, to body or exit_ */
static void loop_test(Node *n, int is_for, Var *iv, Ty *it, u32 end_slot, u32 step_slot, u32 body, u32 exit_)
{
    if (is_for) {
        u32 i = load(var_addr(iv), it), e = load(ir_slot_addr(F, end_slot, 0), it);
        u32 cond = ir_ins(F, it->k == K_INT ? OP_SLT : OP_ULT, IT_I32, i, e);
        if (step_slot && it->k == K_INT) { /* a step below 0 counts down: while i > b */
            u32 s = load(ir_slot_addr(F, step_slot, 0), it), up = ir_ins(F, OP_SGT, IT_I32, s, zero(it));
            u32 down = ir_ins(F, OP_SGT, IT_I32, i, e);
            cond = ir_ins(F, OP_OR, IT_I32, ir_ins(F, OP_AND, IT_I32, up, cond),
                          ir_ins(F, OP_AND, IT_I32, ir_ins(F, OP_XOR, IT_I32, up, ir_const(F, IT_I32, 1)), down));
        }
        ir_br(F, cond, body, exit_);
    } else
        ir_br(F, truth(gen(n->kid[1]), n->kid[1]->ty), body, exit_);
}

/* @ c body, @ i a..b body: rotated, as mcc's parser makes loops (its vectoriser looks for them so): the test once
   before the body, then again at the bottom (after the step), back to the body */
static void gen_loop(Node *n)
{
    u32 sb = brk_blk, sc = cont_blk, k, body_from;
    u32 body = ir_new_block(F), latch = ir_new_block(F), exit_ = ir_new_block(F);
    u32 end_slot = 0;
    Var *iv = 0;
    Ty *it = 0;
    int is_for = n->n >= 3 && n->kid[1]->k == N_SYM && is(head(n->kid[2]), "..") && n->kid[2]->n >= 3 && n->kid[2]->ty;
    u32 step_slot = 0;
    if (is_for) {
        Node *r = n->kid[2];
        iv = n->kid[1]->var;
        it = iv->ty;
        store(var_addr(iv), it, conv(gen(r->kid[1]), r->kid[1]->ty, it));
        end_slot = new_slot(it);
        store(ir_slot_addr(F, end_slot, 0), it, conv(gen(r->kid[2]), r->kid[2]->ty, it));
        if (r->n == 4) { /* a step, evaluated once */
            step_slot = new_slot(it);
            store(ir_slot_addr(F, step_slot, 0), it, conv(gen(r->kid[3]), r->kid[3]->ty, it));
        }
        body_from = 3;
    } else
        body_from = 2;
    loop_test(n, is_for, iv, it, end_slot, step_slot, body, exit_);
    F->cur = body;
    brk_blk = exit_;
    cont_blk = latch;
    for (k = body_from; k < n->n; k++)
        gen(n->kid[k]);
    ir_jmp(F, latch);
    F->cur = latch;
    if (is_for)
        store(var_addr(iv), it, arith("+", load(var_addr(iv), it),
                                      step_slot ? load(ir_slot_addr(F, step_slot, 0), it) : ir_const(F, ity(it), 1), it));
    loop_test(n, is_for, iv, it, end_slot, step_slot, body, exit_);
    F->cur = exit_;
    brk_blk = sb;
    cont_blk = sc;
}

static void gen_ret(Node *n)
{
    Ty *rt = cur->ret;
    if (rt->k == K_REC) {
        if (n->n == 2)
            store(sret, rt, conv(gen(n->kid[1]), node_aty(n->kid[1]), rt));
        else
            clear(sret, rt);
        ir_ret(F, 0);
    } else if (n->n == 2) {
        u32 v = gen(n->kid[1]);
        ir_ret(F, rt->k == K_VOID ? 0 : conv(v, n->kid[1]->ty, rt));
    } else
        ir_ret(F, rt->k == K_VOID ? 0 : zero(rt));
}

static Fn *libc_fn(const char *name)
{
    Fn *f = fn_find(intern_cstr(name));
    if (!f)
        die("internal: %s is not declared", name);
    return f;
}

/* the object's symbol of a name: macOS's C names begin with '_' */
static u32 named_sym(u32 name)
{
    char b[200];
    if (opt_target == TARGET_LINUX)
        return obj_named_sym(O, name);
    sprintf(b, "_%.190s", intern_str(name));
    return obj_named_sym(O, intern_cstr(b));
}

static u32 fn_sym(Fn *f)
{
    if (!f->sym) {
        char b[160];
        int own = f->shared && f->file > 1; /* name$file: a library's, when another file has a function of its name */
        if (own)
            sprintf(b, "%.140s$%u", intern_str(f->name), (unsigned)f->file);
        f->sym = named_sym(own ? intern_cstr(b) : f->name);
        O->syms[f->sym].global = (u8)!f->lambda;
    }
    return f->sym;
}

/* one value's conversion in a printf format, and its argument; a record as {a b} */
static void pr_flush(Buf *fmt, u32 *args, u32 na);
static void pr_seq(u32 base, u32 count, Ty *et, int map);

static void pr_val(Buf *fmt, u32 **args, u32 *na, u32 *cap, u32 v, Ty *t, int lit)
{
    const char *f;
    if (t->slice && (t->b == t_u8 || t->b == t_i8)) { /* text */
        buf_put(fmt, "%.*s", 4);
        if (*na + 2 >= *cap) {
            *cap *= 2;
            *args = (u32 *)xrealloc(*args, *cap * sizeof(u32));
        }
        (*args)[(*na)++] = ir_ins(F, OP_TRUNC, IT_I32, ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, 8))), 0);
        (*args)[(*na)++] = ir_load(F, IT_I64, M_64, v);
        return;
    }
    if (t->slice || t->map) { /* (inside a record or a slice) */
        buf_u8(fmt, t->map ? '{' : '[');
        pr_flush(fmt, *args, *na);
        *na = 1;
        pr_seq(ir_load(F, IT_I64, M_64, v), ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, t->map ? 16 : 8))),
               t->b, t->map);
        buf_u8(fmt, t->map ? '}' : ']');
        return;
    }
    if (t->k == K_REC) {
        u32 k;
        buf_u8(fmt, '{');
        for (k = 0; k < t->nf; k++) {
            Ty *ft = t->fty[k];
            u32 a = t->foff[k] ? ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, t->foff[k])) : v;
            if (k)
                buf_u8(fmt, ' ');
            pr_val(fmt, args, na, cap, load(a, ft), decay(ft), 0);
        }
        buf_u8(fmt, '}');
        return;
    }
    if (lit && t->k != K_FLT)
        t = t_i64;
    if (t->k == K_FLT) {
        f = "%g";
        v = conv(v, t, t_f64);
    } else if (t->k == K_PTR || t->k == K_FN)
        f = t->k == K_PTR && (t->b == t_u8 || t->b == t_i8) ? "%s" : "%p";
    else if (t->sz == 8)
        f = t->k == K_INT ? "%ld" : "%lu";
    else {
        f = t->k == K_INT ? "%d" : "%u";
        v = conv(v, t, t->k == K_INT ? t_i32 : t_u32);
    }
    buf_put(fmt, f, strlen(f));
    if (*na == *cap) {
        *cap *= 2;
        *args = (u32 *)xrealloc(*args, *cap * sizeof(u32));
    }
    (*args)[(*na)++] = v;
}


static u32 pr_to; /* fm: the FILE (open_memstream's) pr's code writes to; 0: stdout, printf */

static void pr_flush(Buf *fmt, u32 *args, u32 na)
{
    Node sn;
    buf_u8(fmt, 0);
    memset(&sn, 0, sizeof sn);
    sn.s = (char *)fmt->p;
    sn.n = (u32)fmt->len - 1;
    args[0] = ir_addr(F, str_sym(&sn), 0);
    if (pr_to) {
        u32 *a = (u32 *)xmalloc((na + 1) * sizeof(u32));
        a[0] = pr_to;
        memcpy(a + 1, args, na * sizeof(u32));
        ir_call(F, IT_I32, ir_addr(F, csym("fprintf"), 0), a, na + 1, 2, 0);
        free(a);
    } else
        ir_call(F, IT_I32, ir_addr(F, fn_sym(libc_fn("printf")), 0), args, na, 1, 0);
    fmt->len = 0;
}

/* a slice (or an array) printed as [a b c]: a loop of printf("%.*s<element>", i != 0, " ", element); a map's places
   (map: et is its entry record), the full ones as {k:v k:v} */
static void pr_seq(u32 base, u32 count, Ty *et, int map)
{
    u32 cap = 16, *args = (u32 *)xmalloc(cap * sizeof(u32)), na = 4;
    u32 is_ = ir_new_slot(F, 8, 8), ns = ir_new_slot(F, 8, 8), headb = ir_new_block(F), body = ir_new_block(F),
        next = ir_new_block(F), exit_ = ir_new_block(F), i, p, done;
    Buf fmt;
    Node sp;
    memset(&fmt, 0, sizeof fmt);
    memset(&sp, 0, sizeof sp);
    sp.s = " ";
    sp.n = 1;
    store(ir_slot_addr(F, is_, 0), t_i64, ir_const(F, IT_I64, 0));
    store(ir_slot_addr(F, ns, 0), t_i64, ir_const(F, IT_I64, 0));
    ir_jmp(F, headb);
    F->cur = headb;
    i = load(ir_slot_addr(F, is_, 0), t_i64);
    ir_br(F, ir_ins(F, OP_SLT, IT_I32, i, count), body, exit_);
    F->cur = body;
    p = ir_ins(F, OP_ADD, IT_I64, base, ir_ins(F, OP_MUL, IT_I64, i, ir_const(F, IT_I64, ty_size(et))));
    if (map) {
        u32 full = ir_new_block(F);
        ir_br(F, ir_ins(F, OP_NE, IT_I32, load(p, t_u64), ir_const(F, IT_I64, 0)), full, next);
        F->cur = full;
    }
    done = load(ir_slot_addr(F, ns, 0), t_i64);
    buf_put(&fmt, "%.*s", 4);
    args[1] = ir_ins(F, OP_NE, IT_I32, done, ir_const(F, IT_I64, 0));
    args[2] = ir_addr(F, str_sym(&sp), 0);
    na = 3;
    if (map) {
        Ty *kt = et->fty[1], *vt = et->fty[2];
        u32 ka = ir_ins(F, OP_ADD, IT_I64, p, ir_const(F, IT_I64, et->foff[1]));
        u32 va = ir_ins(F, OP_ADD, IT_I64, p, ir_const(F, IT_I64, et->foff[2]));
        pr_val(&fmt, &args, &na, &cap, kt->k == K_REC ? ka : load(ka, kt), decay(kt), 0);
        buf_u8(&fmt, ':');
        pr_val(&fmt, &args, &na, &cap, vt->k == K_REC ? va : load(va, vt), decay(vt), 0);
    } else
        pr_val(&fmt, &args, &na, &cap, load(p, et), decay(et), 0);
    pr_flush(&fmt, args, na);
    store(ir_slot_addr(F, ns, 0), t_i64, ir_ins(F, OP_ADD, IT_I64, done, ir_const(F, IT_I64, 1)));
    ir_jmp(F, next);
    F->cur = next;
    store(ir_slot_addr(F, is_, 0), t_i64, ir_ins(F, OP_ADD, IT_I64, i, ir_const(F, IT_I64, 1)));
    ir_jmp(F, headb);
    F->cur = exit_;
    buf_free(&fmt);
    free(args);
}

/* pr a b c: printf with a format made from the types, a space between, a newline after (nl) */
static void gen_pr(Node *n, int nl)
{
    Buf fmt;
    u32 cap = 16, *args = (u32 *)xmalloc(cap * sizeof(u32)), k, na = 1;
    memset(&fmt, 0, sizeof fmt);
    for (k = 1; k < n->n; k++) {
        Node *a = n->kid[k];
        Ty *at = node_aty(a);
        u32 v = gen(a);
        if (k > 1 && nl) /* (pr's are spaced; fm's joined) */
            buf_u8(&fmt, ' ');
        if (at->slice && (at->b == t_u8 || at->b == t_i8)) { /* []u8: its bytes, as text */
            buf_put(&fmt, "%.*s", 4);
            if (na + 2 >= cap) {
                cap *= 2;
                args = (u32 *)xrealloc(args, cap * sizeof(u32));
            }
            args[na++] = ir_ins(F, OP_TRUNC, IT_I32, ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, 8))), 0);
            args[na++] = ir_load(F, IT_I64, M_64, v);
            continue;
        }
        if (at->slice || (at->k == K_ARR && at->b != t_u8 && at->b != t_i8)) {
            u32 base = v, count;
            if (at->slice) {
                count = ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, 8)));
                base = ir_load(F, IT_I64, M_64, v);
            } else
                count = ir_const(F, IT_I64, at->n);
            buf_u8(&fmt, '[');
            pr_flush(&fmt, args, na);
            na = 1;
            pr_seq(base, count, at->b, 0);
            buf_u8(&fmt, ']');
            continue;
        }
        if (at->map) {
            buf_u8(&fmt, '{');
            pr_flush(&fmt, args, na);
            na = 1;
            pr_seq(ir_load(F, IT_I64, M_64, v), ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, v, ir_const(F, IT_I64, 16))), at->b, 1);
            buf_u8(&fmt, '}');
            continue;
        }
        pr_val(&fmt, &args, &na, &cap, v, decay(a->ty), a->lit);
    }
    if (nl)
        buf_u8(&fmt, '\n');
    pr_flush(&fmt, args, na);
    buf_free(&fmt);
    free(args);
}

/* fm a b c: what pr a b c prints (without its newline), as a new []u8: snprintf twice, to measure, then to write */
static u32 gen_fm(Node *n)
{
    /* f = open_memstream(&p, &len); what pr prints, to f; fclose(f); {p len} */
    u32 ps = ir_new_slot(F, 8, 8), ls = ir_new_slot(F, 8, 8), a[2], f, saved = pr_to;
    a[0] = ir_slot_addr(F, ps, 0);
    a[1] = ir_slot_addr(F, ls, 0);
    f = ir_call(F, IT_I64, ir_addr(F, csym("open_memstream"), 0), a, 2, 0xffffffffU, 0);
    pr_to = f;
    gen_pr(n, 0);
    pr_to = saved;
    ir_call(F, IT_I32, ir_addr(F, csym("fclose"), 0), &f, 1, 0xffffffffU, 0);
    return mk_slice(n->ty, load(ir_slot_addr(F, ps, 0), t_i64), load(ir_slot_addr(F, ls, 0), t_i64));
}

static u32 gen_call(Node *n)
{
    Fn *f = n->fn;
    u32 *args = (u32 *)xmalloc((n->n + 2) * sizeof(u32)), k, v, res = 0, *argv = args;
    Ty *rt = f->ret ? f->ret : t_i64;
    if (rt->k == K_REC) {
        res = ir_slot_addr(F, new_slot(rt), 0);
        *args++ = res;
    }
    for (k = 1; k < n->n; k++) {
        Node *a = n->kid[k];
        Ty *t = decay(a->ty);
        v = gen(a);
        if (k - 1 < f->nparams)
            v = conv(v, node_aty(a), f->pty[k - 1]);
        else if (t->k == K_FLT) /* the C promotions, for what '...' takes */
            v = conv(v, a->ty, t_f64);
        else if (a->lit)
            v = conv(v, a->ty, t_i64);
        else if (ty_isint(t) && t->sz < 4)
            v = conv(v, a->ty, t_i32);
        args[k - 1] = v;
    }
    v = ir_call(F, rt->k == K_REC ? IT_VOID : ity(rt), ir_addr(F, fn_sym(f), 0), argv, n->n - 1 + (res != 0),
                f->variadic ? f->nparams : 0xffffffffU, 0);
    free(argv);
    if (res)
        return res;
    /* (a call of a function whose type was guessed while it was being worked out: say what it gave as n's type) */
    return rt->k == K_VOID ? 0 : conv(v, rt, n->ty->k == K_VOID ? rt : n->ty);
}

static u32 gen_assign(Node *n)
{
    const char *h = head(n);
    Node *l = n->kid[1], *r = n->kid[2];
    Ty *t;
    u32 addr, v;
    if (is(h, "=")) {
        u32 rv = gen(r);
        addr = lv_addr(l, &t);
        v = conv(rv, node_aty(r), t);
        store(addr, t, v);
        return v;
    }
    addr = lv_addr(l, &t);
    {
        char op[4];
        u32 old = load(addr, t), rv = gen(r);
        size_t len = strlen(h) - 1;
        memcpy(op, h, len);
        op[len] = 0;
        if (t->k == K_PTR)
            v = ptr_arith(op, old, t, rv, r->ty, t);
        else if (op[0] == '<' || op[0] == '>')
            v = arith(op, old, conv(rv, r->ty, t), t);
        else {
            Ty *u = ty_unify(t, 0, r->ty, r->lit);
            v = conv(arith(op, conv(old, t, u), conv(rv, r->ty, u), u), u, t);
        }
    }
    store(addr, t, v);
    return v;
}

/* a call through a function's address */
static u32 gen_icall(Node *n)
{
    Ty *ft = n->kid[0]->ty, *rt;
    Fn *g = ft->lam ? n->fn : 0; /* a lambda: its copy for these arguments, called by name, given the env */
    u32 *args = (u32 *)xmalloc((n->n + 2) * sizeof(u32)), k, callee = gen(n->kid[0]), v, res = 0, *argv = args, env = 0;
    rt = g ? g->ret : ft->b;
    if (g) {
        env = g->ncap ? ir_load(F, IT_I64, M_64, callee) : 0;
        callee = ir_addr(F, fn_sym(g), 0);
    }
    if (rt->k == K_REC) {
        res = ir_slot_addr(F, new_slot(rt), 0);
        *args++ = res;
    }
    if (env)
        *args++ = env;
    for (k = 1; k < n->n; k++)
        args[k - 1] = conv(gen(n->kid[k]), node_aty(n->kid[k]), g ? g->pty[k - 1] : ft->fty[k - 1]);
    v = ir_call(F, rt->k == K_REC ? IT_VOID : ity(rt), callee, argv, n->n - 1 + (res != 0) + (env != 0), 0xffffffffU, 0);
    free(argv);
    return res ? res : v;
}

static u32 gen_list(Node *n)
{
    const char *h = head(n);
    u32 na = n->n - 1, k, v;
    if (n->op == 2)
        return gen_icall(n);
    if (is(h, "fn")) {
        /* a lambda: {env}, env the addresses of the variables around it that its copies use, here and now */
        Fn *f = n->fn;
        u32 lam = ir_slot_addr(F, ir_new_slot(F, 8, 8), 0), env = 0;
        if (f->ncapv) {
            env = f->esc || (f->of && f->of->esc) ? heap(8 * f->ncapv) : ir_slot_addr(F, ir_new_slot(F, 8 * f->ncapv, 8), 0);
            for (k = 0; k < f->ncapv; k++)
                ir_store(F, M_64, k ? ir_ins(F, OP_ADD, IT_I64, env, ir_const(F, IT_I64, 8 * k)) : env, var_addr(f->capv[k]));
        }
        ir_store(F, M_64, lam, env ? env : ir_const(F, IT_I64, 0));
        return lam;
    }
    if (is(h, "do")) {
        v = 0;
        for (k = 1; k < n->n; k++)
            v = gen(n->kid[k]);
        return v;
    }
    if (is(h, "?"))
        return gen_if(n);
    if (is(h, "@")) {
        if (n->i == 1)
            gen_each(n);
        else
            gen_loop(n);
        return 0;
    }
    if (is(h, "^") && na <= 1) {
        gen_ret(n);
        return 0;
    }
    if (is(h, "br") || is(h, "co")) {
        ir_jmp(F, h[0] == 'b' ? brk_blk : cont_blk);
        return 0;
    }
    if (is(h, "pr")) {
        gen_pr(n, 1);
        return 0;
    }
    if (is(h, "sync") && na == 0) {
        if (dev_gen)
            gen_barrier();
        else {
            ir_call(F, IT_I32, ir_addr(F, csym("cudaDeviceSynchronize"), 0), 0, 0, 0xffffffffU, 0);
            gpu_used = 1;
        }
        return 0;
    }
    if (is(h, "go")) {
        gen_launch(n);
        return 0;
    }
    if (is(h, "xadd") && na == 2)
        return gen_xadd(n);
    if (is(h, "gm") && (na == 1 || na == 2))
        return gen_gm(n);
    if (is(h, "as"))
        return gen_asm(n);
    if (is(h, "ar")) { /* [a b c]: a slot of the array, filled */
        Ty *at = n->ty, *et = at->b;
        u32 s = new_slot(at), base = ir_slot_addr(F, s, 0);
        for (k = 1; k < n->n; k++) {
            Node *e = n->kid[k];
            u32 a = k > 1 ? ir_ins(F, OP_ADD, IT_I64, base, ir_const(F, IT_I64, (k - 1) * ty_size(et))) : base;
            store(a, et, conv(gen(e), node_aty(e), et));
        }
        return base;
    }
    if (is(h, "mk") && na == 2) { /* calloc(n, sz(T)), as a []T of n */
        u32 a[2], cnt = conv(gen(n->kid[2]), n->kid[2]->ty, t_i64);
        a[0] = cnt;
        a[1] = ir_const(F, IT_I64, ty_size(n->ty->b));
        if (n->i) { /* (an element-wise expression's: each element written, so malloc) */
            a[0] = ir_ins(F, OP_MUL, IT_I64, cnt, a[1]);
            return mk_slice(n->ty, ir_call(F, IT_I64, ir_addr(F, fn_sym(libc_fn("malloc")), 0), a, 1, 0xffffffffU, 0), cnt);
        }
        return mk_slice(n->ty, ir_call(F, IT_I64, ir_addr(F, fn_sym(libc_fn("calloc")), 0), a, 2, 0xffffffffU, 0), cnt);
    }
    if (is(h, "sh"))
        return 0;
    if (is(h, "fm"))
        return gen_fm(n);
    if (is(h, ":") && na == 2) {
        if (n->var) { /* x:T declares x, zero */
            clear(var_addr(n->var), n->var->ty);
            return 0;
        }
        return conv(gen(n->kid[1]), n->kid[1]->ty, n->ty);
    }
    if (na == 2 && h[strlen(h) - 1] == '=' && !is(h, "==") && !is(h, "!=") && !is(h, "<=") && !is(h, ">="))
        return gen_assign(n);
    if (na == 1 && is(h, "-")) {
        v = gen(n->kid[1]);
        return n->ty->k == K_FLT ? ir_ins(F, OP_FNEG, ity(n->ty), v, 0) : norm(ir_ins(F, OP_NEG, ity(n->ty), v, 0), n->ty);
    }
    if (na == 1 && is(h, "~"))
        return norm(ir_ins(F, OP_NOT, ity(n->ty), gen(n->kid[1]), 0), n->ty);
    if (na == 1 && is(h, "!"))
        return ir_ins(F, OP_EQ, IT_I32, truth(gen(n->kid[1]), n->kid[1]->ty), ir_const(F, IT_I32, 0));
    if (is(h, "[]") && (na == 1 || is(head(n->kid[2]), ".."))) {
        /* a[lo..hi], a[]: the slice */
        Node *a = n->kid[1];
        Ty *at = node_aty(a);
        u32 base = gen(a), lo, hi;
        u64 esz = ty_size(n->ty->b);
        if (a->ty->slice) {
            hi = ir_load(F, IT_I64, M_64, ir_ins(F, OP_ADD, IT_I64, base, ir_const(F, IT_I64, 8)));
            base = ir_load(F, IT_I64, M_64, base);
        } else
            hi = ir_const(F, IT_I64, at->k == K_ARR ? at->n : 0);
        if (na == 1)
            return mk_slice(n->ty, base, hi);
        lo = from_end(n->kid[2]->kid[1], hi, at->k != K_PTR);
        if (n->kid[2]->n == 3) /* (a[lo..]: hi is the length) */
            hi = from_end(n->kid[2]->kid[2], hi, at->k != K_PTR);
        return mk_slice(n->ty, ir_ins(F, OP_ADD, IT_I64, base, ir_ins(F, OP_MUL, IT_I64, lo, ir_const(F, IT_I64, esz))),
                        ir_ins(F, OP_SUB, IT_I64, hi, lo));
    }
    if ((na == 1 && is(h, "*")) || is(h, "[]") || is(h, ".")) {
        Ty *t;
        u32 a = lv_addr(n, &t);
        return load(a, t);
    }
    if (na == 1 && is(h, "&")) {
        Ty *t;
        Node *e = n->kid[1];
        if (e->k == N_SYM && !e->var)
            return ir_addr(F, fn_sym(e->fn), 0);
        if (e->k == N_SYM && e->var->ty->k == K_ARR)
            return var_addr(e->var);
        return lv_addr(e, &t);
    }
    if (is(h, "&&") || is(h, "||"))
        return logic(n, h[0] == '&');
    if (na == 2 && (is(h, "==") || is(h, "!=") || is(h, "<") || is(h, "<=") || is(h, ">") || is(h, ">=")))
        return compare(h, n->kid[1], n->kid[2]);
    if (na >= 2 && (strchr("+-*/%&|^", h[0]) || is(h, "<<") || is(h, ">>"))) {
        /* arithmetic, folded from the left as the checker did */
        Node *a = n->kid[1];
        Ty *t = a->ty;
        int lit = a->lit;
        v = gen(a);
        for (k = 2; k < n->n; k++) {
            Node *b = n->kid[k];
            Ty *tb = b->ty, *u;
            u32 bv = gen(b);
            if ((h[0] == '+' || h[0] == '-') && (decay(t)->k == K_PTR || decay(tb)->k == K_PTR)) {
                Ty *res = (h[0] == '-' && decay(t)->k == K_PTR && decay(tb)->k == K_PTR) ? t_i64 : decay(t)->k == K_PTR ? decay(t) : decay(tb);
                v = ptr_arith(h, v, t, bv, tb, res);
                t = res;
                lit = 0;
                continue;
            }
            if (h[0] == '<' || h[0] == '>') {
                u = k == n->n - 1 ? n->ty : decay(t);
                v = arith(h, conv(v, t, u), conv(bv, tb, u), u);
                t = u;
                continue;
            }
            u = k == n->n - 1 ? n->ty : ty_unify(t, lit, tb, b->lit);
            v = arith(h, conv(v, t, u), conv(bv, tb, u), u);
            t = u;
            lit = lit && b->lit;
        }
        return v;
    }
    if (!n->fn && n->ty->k == K_REC) { /* P(a b): a new record */
        u32 a = ir_slot_addr(F, new_slot(n->ty), 0);
        Ty *r = n->ty;
        clear(a, r);
        for (k = 1; k < n->n; k++) {
            u32 fv = conv(gen(n->kid[k]), node_aty(n->kid[k]), r->fty[k - 1]);
            store(r->foff[k - 1] ? ir_ins(F, OP_ADD, IT_I64, a, ir_const(F, IT_I64, r->foff[k - 1])) : a, r->fty[k - 1], fv);
        }
        return a;
    }
    return gen_call(n);
}

static u64 sz_of(Node *n);

static u32 csym(const char *name)
{
    return named_sym(intern_cstr(name));
}

/* threadIdx, blockIdx, blockDim, gridDim are objects of three u32 that the PTX back end knows by their names */
static u32 gen_special(u32 k)
{
    static const char *const obj[] = {"threadIdx", "blockIdx", "blockDim", "gridDim"};
    if (k >= 12) { /* ix: blockIdx.x * blockDim.x + threadIdx.x */
        u32 a = k - 12;
        return ir_ins(F, OP_ADD, IT_I32, ir_ins(F, OP_MUL, IT_I32, gen_special(3 + a), gen_special(6 + a)), gen_special(a));
    }
    return ir_load(F, IT_I32, M_32, ir_addr(F, csym(obj[k / 3]), (k % 3) * 4));
}

/* inline assembly of the device (the asm statements' table is ours: mcc's parser does not run) */
static u32 nasm;

static u32 asm_new(const char *tmpl, const AsmOp *ops, u32 nops)
{
    AsmStmt *st;
    asm_stmts = (AsmStmt *)xrealloc(asm_stmts, (nasm + 1) * sizeof(AsmStmt));
    st = &asm_stmts[nasm];
    memset(st, 0, sizeof *st);
    st->tmpl = (char *)xmalloc(strlen(tmpl) + 1);
    strcpy(st->tmpl, tmpl);
    st->ops = (AsmOp *)xmalloc((nops + 1) * sizeof(AsmOp));
    memcpy(st->ops, ops, nops * sizeof(AsmOp));
    st->nops = nops;
    st->dev = 1;
    return nasm++;
}

/* as T "template" operands...: the host's inline assembly (check.c says what it takes) */
static u32 gen_asm(Node *n)
{
    AsmOp ops[64];
    u32 args[64], nops = 0, nargs = 0, k, idx, call, out;
    Ty *rt = n->ty;
    Node *tn = n->kid[1];
    u64 clob = 0;
    if (n->n > 64 + 3)
        ml_error(n, "too many operands");
    memset(ops, 0, sizeof ops);
    for (k = 0; k < 64; k++)
        ops[k].reg = ops[k].tied = -1;
    if (rt->k != K_VOID) {
        ops[0].kind = 'r';
        ops[0].out = 1;
        ops[0].ty = (u8)ity(rt);
        ops[0].cls = (u8)(dev_gen ? (ty_size(rt) == 8 ? 'l' : 'r') : ty_size(rt)); /* (PTX: the constraint's letter) */
        if (head(tn) && is(head(tn), ":") && tn->n == 3 && tn->kid[2]->k == N_SYM)
            ops[0].reg = (signed char)ml_asm_reg(intern_str(tn->kid[2]->sym));
        nops = 1;
    }
    for (k = 3; k < n->n; k++) {
        Node *a = n->kid[k];
        int reg = -1;
        Ty *t;
        if (a->k == N_STR && a->s[0] == '~') {
            int r = ml_asm_reg(a->s + 1);
            if (r >= 0)
                clob |= (u64)1 << r;
            continue;
        }
        if (head(a) && is(head(a), ":") && a->n == 3 && a->kid[2]->k == N_SYM && ml_asm_reg(intern_str(a->kid[2]->sym)) >= 0) {
            reg = ml_asm_reg(intern_str(a->kid[2]->sym));
            a = a->kid[1];
        }
        t = a->lit ? t_i64 : a->ty->slice ? ty_ptr(a->ty->b) : decay(node_aty(a)); /* (a slice: its p) */
        args[nargs++] = conv(gen(a), a->ty, t);
        ops[nops].kind = 'r';
        ops[nops].ty = (u8)ity(t);
        ops[nops].cls = (u8)(dev_gen ? (ty_size(t) == 8 ? 'l' : 'r') : ty_size(t));
        ops[nops].reg = (signed char)reg;
        nops++;
    }
    idx = asm_new(n->kid[2]->s, ops, nops);
    asm_stmts[idx].dev = (u8)dev_gen;
    asm_stmts[idx].clobbers = clob;
    call = ir_call(F, IT_VOID, ir_const(F, IT_I64, idx), args, nargs, nargs, IF_ASM);
    if (rt->k == K_VOID)
        return 0;
    out = ir_raw(F, OP_ASMOUT, ity(rt), call, 0);
    ir_append(F, F->cur, out);
    return out;
}

/* bar.sync 0 */
static u32 gen_barrier(void)
{
    static u32 idx = 0xffffffffU;
    if (idx == 0xffffffffU)
        idx = asm_new("bar.sync 0;", 0, 0);
    return ir_call(F, IT_VOID, ir_const(F, IT_I64, idx), 0, 0, 0, IF_ASM);
}

/* atom.add.T old, [p], v: what CUDA's atomicAdd is; kind 0 u32, 1 u64, 2 f32, 3 f64 */
static u32 dev_atom_add(u32 p, u32 v, int kind)
{
    static u32 idx[4] = {0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU};
    static const char *const tmpl[4] = {"atom.add.u32 %0, [%1], %2;", "atom.add.u64 %0, [%1], %2;",
                                        "atom.add.f32 %0, [%1], %2;", "atom.add.f64 %0, [%1], %2;"};
    static const u8 ity_[4] = {IT_I32, IT_I64, IT_F32, IT_F64}, cls[4] = {'r', 'l', 'f', 'd'};
    u32 a[2], call, out;
    if (idx[kind] == 0xffffffffU) {
        AsmOp ops[3];
        int k;
        memset(ops, 0, sizeof ops);
        for (k = 0; k < 3; k++) {
            ops[k].kind = 'r';
            ops[k].reg = -1;
            ops[k].tied = -1;
            ops[k].ty = k == 1 ? IT_I64 : ity_[kind];
            ops[k].cls = k == 1 ? 'l' : cls[kind];
        }
        ops[0].out = 1;
        idx[kind] = asm_new(tmpl[kind], ops, 3);
    }
    a[0] = p;
    a[1] = v;
    call = ir_call(F, IT_VOID, ir_const(F, IT_I64, idx[kind]), a, 2, 2, IF_ASM);
    out = ir_raw(F, OP_ASMOUT, ity_[kind], call, 0);
    ir_append(F, F->cur, out);
    return out;
}

/* a dim3 of n, 1, 1 */
static u32 dim3(Node *n)
{
    u32 a = ir_slot_addr(F, ir_new_slot(F, 12, 4), 0), k;
    for (k = 0; k < 3; k++) {
        Node *e = n->op == 3 ? (k < n->n ? n->kid[k] : 0) : (k ? 0 : n); /* (x y z), or one number */
        store(k ? ir_ins(F, OP_ADD, IT_I64, a, ir_const(F, IT_I64, 4 * k)) : a, t_u32,
              e ? conv(gen(e), e->ty, t_u32) : ir_const(F, IT_I32, 1));
    }
    return a;
}

/* go k grid block args...: __mcuda_launch(module, "k", grid, block, 0, 0, the address of each argument) */
static void gen_launch(Node *n)
{
    Fn *f = n->kid[1]->fn;
    u32 na = n->n - 4, k, la[7], arr = ir_slot_addr(F, ir_new_slot(F, 8 * (na ? na : 1), 8), 0);
    Node sn;
    for (k = 0; k < na; k++) {
        Node *a = n->kid[4 + k];
        Ty *t = f->pty[k];
        u32 cell = ir_slot_addr(F, ir_new_slot(F, 8, 8), 0);
        store(cell, t, conv(gen(a), node_aty(a), t));
        ir_store(F, M_64, ir_ins(F, OP_ADD, IT_I64, arr, ir_const(F, IT_I64, 8 * k)), cell);
    }
    memset(&sn, 0, sizeof sn);
    sn.s = (char *)intern_str(f->name);
    sn.n = (u32)strlen(sn.s);
    la[0] = ir_addr(F, ptx_module(O), 0);
    la[1] = ir_addr(F, str_sym(&sn), 0);
    la[2] = dim3(n->kid[2]);
    la[3] = dim3(n->kid[3]);
    la[4] = ir_const(F, IT_I64, 0);
    la[5] = ir_const(F, IT_I64, 0);
    la[6] = arr;
    ir_call(F, IT_I32, ir_addr(F, csym("__mcuda_launch"), 0), la, 7, 0xffffffffU, 0);
    gpu_used = 1;
}

static u32 gen_xadd(Node *n)
{
    Ty *t = n->ty;
    u32 lg = t->sz == 4 ? 2 : 3, a[2];
    a[0] = gen(n->kid[1]);
    a[1] = conv(gen(n->kid[2]), n->kid[2]->ty, t);
    if (dev_gen)
        return dev_atom_add(a[0], a[1], (t->k == K_FLT ? 2 : 0) + (lg == 3));
    if (t->k == K_FLT) { /* (the host's code runs on one thread) */
        u32 old = load(a[0], t);
        store(a[0], t, arith("+", old, a[1], t));
        return old;
    }
    return ir_call(F, lg == 3 ? IT_I64 : IT_I32, ir_const(F, IT_I64, (u64)ATOM_ADD | lg << 8), a, 2, 2, IF_ATOMIC);
}

static u32 gen_gm(Node *n)
{
    u32 p = ir_slot_addr(F, ir_new_slot(F, 8, 8), 0), a[3];
    a[0] = p;
    if (n->n == 3) /* gm T n */
        a[1] = ir_ins(F, OP_MUL, IT_I64, conv(gen(n->kid[2]), n->kid[2]->ty, t_u64), ir_const(F, IT_I64, ty_size(n->ty->b)));
    else
        a[1] = conv(gen(n->kid[1]), n->kid[1]->ty, t_u64);
    a[2] = ir_const(F, IT_I32, 1);
    ir_call(F, IT_I32, ir_addr(F, csym("cudaMallocManaged"), 0), a, 3, 0xffffffffU, 0);
    gpu_used = 1;
    a[2] = a[1]; /* (cleared, as calloc's) */
    a[0] = ir_load(F, IT_I64, M_64, p);
    a[1] = ir_const(F, IT_I32, 0);
    ir_call(F, IT_I64, ir_addr(F, fn_sym(libc_fn("memset")), 0), a, 3, 0xffffffffU, 0);
    return ir_load(F, IT_I64, M_64, p);
}

/* -g: where a node is, as mcc's locations are (its file's base, from src_load, and the byte's offset) */
static SrcFile *dsrc[256];
static u32 *dline[256], dnl[256];

static u32 node_loc(Node *n)
{
    u32 f = n->file;
    if (!opt_debug || !f || f >= ml_nfiles || !n->line)
        return 0;
    if (!dsrc[f]) {
        SrcFile *s = src_load(ml_files[f]);
        u32 cap = 64;
        size_t k;
        if (!s)
            return 0;
        dsrc[f] = s;
        dline[f] = (u32 *)xmalloc(cap * sizeof(u32));
        dline[f][0] = 0;
        dnl[f] = 1;
        for (k = 0; k < s->len; k++)
            if (s->data[k] == '\n') {
                if (dnl[f] == cap) {
                    cap *= 2;
                    dline[f] = (u32 *)xrealloc(dline[f], cap * sizeof(u32));
                }
                dline[f][dnl[f]++] = (u32)k + 1;
            }
    }
    if (n->line > dnl[f])
        return 0;
    return dsrc[f]->base + dline[f][n->line - 1] + (n->col ? n->col - 1 : 0);
}

/* -g: an ml type as mcc's C type, for the debugger (a slice, a map, a lambda: the records they are) */
static struct DwTy { Ty *t; Type *c; } *dtys;
static u32 ndtys, capdtys;

static Type *dw_type(Ty *t)
{
    u32 k;
    Type *c;
    switch (t->k) {
    case K_VOID: return ty_void;
    case K_INT: return t->sz == 1 ? ty_schar : t->sz == 2 ? ty_short : t->sz == 4 ? ty_int : ty_long;
    case K_UINT: return t->sz == 1 ? ty_uchar : t->sz == 2 ? ty_ushort : t->sz == 4 ? ty_uint : ty_ulong;
    case K_FLT: return t->sz == 4 ? ty_float : ty_double;
    case K_PTR: return type_ptr(dw_type(t->b));
    case K_ARR: return type_array(dw_type(t->b), t->n, 1);
    case K_FN: return type_ptr(ty_void);
    }
    for (k = 0; k < ndtys; k++)
        if (dtys[k].t == t)
            return dtys[k].c;
    c = type_record(TY_STRUCT, t->name);
    if (ndtys == capdtys) {
        capdtys = capdtys ? capdtys * 2 : 32;
        dtys = (struct DwTy *)xrealloc(dtys, capdtys * sizeof *dtys);
    }
    dtys[ndtys].t = t;
    dtys[ndtys++].c = c; /* (before its fields: a record may point to itself) */
    {
        Field *fs = (Field *)xmalloc((t->nf ? t->nf : 1) * sizeof(Field));
        memset(fs, 0, (t->nf ? t->nf : 1) * sizeof(Field));
        for (k = 0; k < t->nf; k++) {
            fs[k].name = t->fname[k];
            fs[k].ty = dw_type(t->fty[k]);
            fs[k].next = k + 1 < t->nf ? &fs[k + 1] : 0;
        }
        type_layout(c, t->nf ? fs : 0, 0, 0);
    }
    return c;
}

static u32 gen_node(Node *n);

/* n's value; its instructions are given its place in the source (-g) */
static u32 gen(Node *n)
{
    u32 old = ir_loc, l = n->k == N_LIST ? node_loc(n) : 0, v;
    if (l)
        ir_loc = l;
    v = gen_node(n);
    ir_loc = old;
    return v;
}

static u32 gen_node(Node *n)
{
    if (!F->cur)
        return 0; /* (after ^, br, co: nothing more is made until the next block) */
    switch (n->k) {
    case N_INT:
        return n->ty->k == K_FLT ? ir_fconst(F, ity(n->ty), (double)(i64)n->i) : ir_const(F, ity(n->ty), n->i);
    case N_FLT:
        return ir_fconst(F, ity(n->ty), n->f);
    case N_STR:
        return ir_addr(F, str_sym(n), 0);
    case N_SYM:
        if (!n->var && n->i) /* tx ... iz, in a kernel */
            return gen_special((u32)n->i - 1);
        if (!n->var) /* a function: its address */
            return ir_addr(F, fn_sym(n->fn), 0);
        return load(var_addr(n->var), n->var->ty);
    }
    if (is(head(n), "sz"))
        return ir_const(F, IT_I64, sz_of(n));
    return gen_list(n);
}

/* ---- sizes, constants, globals ---- */

static u64 sz_of(Node *n)
{
    return ty_size(n->kid[1]->ty ? node_aty(n->kid[1]) : ml_type(n->kid[1])); /* (checked: an expression) */
}

/* a constant: integer bits or a double, for a global's initial value */
static int const_eval(Node *n, i64 *iv, double *fv)
{
    const char *h = head(n);
    i64 a, b;
    double fa, fb;
    int fl, fl2;
    if (n->k == N_INT) {
        *iv = (i64)n->i;
        *fv = (double)*iv;
        return 0;
    }
    if (n->k == N_FLT) {
        *fv = n->f;
        *iv = (i64)n->f;
        return 1;
    }
    if (is(h, ":"))
        return const_eval(n->kid[1], iv, fv);
    if (h && n->n == 2 && h[0] == '-') {
        fl = const_eval(n->kid[1], &a, &fa);
        *iv = -a;
        *fv = -fa;
        return fl;
    }
    if (!h || n->n != 3)
        ml_error(n, "a constant expected");
    fl = const_eval(n->kid[1], &a, &fa);
    fl2 = const_eval(n->kid[2], &b, &fb);
    if (fl || fl2) {
        switch (h[0]) {
        case '+': *fv = fa + fb; break;
        case '-': *fv = fa - fb; break;
        case '*': *fv = fa * fb; break;
        case '/': *fv = fa / fb; break;
        default: ml_error(n, "a constant expected");
        }
        *iv = (i64)*fv;
        return 1;
    }
    switch (h[0]) {
    case '+': *iv = a + b; break;
    case '-': *iv = a - b; break;
    case '*': *iv = a * b; break;
    case '/': if (!b) ml_error(n, "division by zero"); *iv = a / b; break;
    case '%': if (!b) ml_error(n, "division by zero"); *iv = a % b; break;
    case '&': *iv = a & b; break;
    case '|': *iv = a | b; break;
    case '^': *iv = a ^ b; break;
    case '<': *iv = (i64)((u64)a << (b & 63)); break;
    case '>': *iv = a >> (b & 63); break;
    default: ml_error(n, "a constant expected");
    }
    *fv = (double)*iv;
    return 0;
}

static void gen_global(Var *v, Node *init)
{
    u64 size = ty_size(v->ty), off;
    u32 al = ty_align(v->ty), sec;
    if (al > 8)
        al = 8;
    if (size >= 16)
        al = al < 8 ? 8 : al;
    v->made = 1;
    if (v->file > 1) { /* a library's: name$file (the program may have one of its name) */
        char b[160];
        sprintf(b, "%.140s$%u", intern_str(v->name), (unsigned)v->file);
        v->sym = named_sym(intern_cstr(b));
    } else
        v->sym = named_sym(v->name);
    O->syms[v->sym].global = 1;
    if (!init) {
        sec = SEC_BSS;
        off = obj_reserve(O, SEC_BSS, size, al);
        O->sec[SEC_BSS].len = (size_t)(off + size);
    } else {
        u8 bytes[8];
        sec = SEC_DATA;
        off = obj_reserve(O, SEC_DATA, size, al);
        memset(bytes, 0, sizeof bytes);
        if (init->k == N_STR) { /* (a []u8: {p n}) */
            buf_put(&O->sec[SEC_DATA], bytes, 8);
            obj_add_reloc(O, SEC_DATA, (u32)off, R_ABS64, str_sym(init), 0);
            if (v->ty->slice) {
                put_u64le(bytes, (u64)init->n);
                buf_put(&O->sec[SEC_DATA], bytes, 8);
            }
        } else {
            i64 iv;
            double fv;
            const_eval(init, &iv, &fv);
            if (v->ty->k == K_FLT && v->ty->sz == 4) {
                float f = (float)fv;
                memcpy(bytes, &f, 4);
            } else if (v->ty->k == K_FLT) {
                memcpy(bytes, &fv, 8);
            } else {
                put_u64le(bytes, (u64)iv);
            }
            buf_put(&O->sec[SEC_DATA], bytes, (size_t)size);
        }
    }
    O->syms[v->sym].sec = (u16)sec;
    O->syms[v->sym].value = off;
    O->syms[v->sym].kind = 2;
    O->syms[v->sym].size = size;
}

/* ---- functions ---- */

/* f's IR in F, as written: nothing optimised yet */
static void gen_body(Fn *f)
{
    Node *d = f->def;
    Var *v;
    u32 k, last = 0;
    Node *lastn = 0;
    int is_main = strcmp(intern_str(f->name), "main") == 0;
    cur = f;
    ir_func_reset(F);
    F->cur = ir_new_block(F);
    F->name = intern_str(f->name);
    F->sym = fn_sym(f);
    if (opt_debug) {
        ir_loc = node_loc(d);
        dwarf_func_loc(F->sym, ir_loc, 0);
    }
    F->ret_ty = (u8)(f->ret->k == K_REC ? IT_VOID : ity(f->ret));
    sret = f->ret->k == K_REC ? ir_add_param(F, IT_I64) : 0;
    cur_env = f->ncap ? ir_add_param(F, IT_I64) : 0;
    for (v = f->vars; v; v = v->next) {
        if (v->cap)
            continue;
        if (v->shared) {
            char nm[160];
            u32 al = ty_align(v->ty);
            sprintf(nm, "__ml_sh_%.60s_%.60s", intern_str(f->name), intern_str(v->name));
            v->sym = csym(nm);
            ptx_shared(v->sym, ty_size(v->ty), al < 16 ? 16 : al, 0);
            continue;
        }
        if (v->boxed) {
            v->slot = ir_new_slot(F, 8, 8);
            ir_store(F, M_64, ir_slot_addr(F, v->slot, 0), heap(ty_size(v->ty)));
        } else
            v->slot = new_slot(v->ty);
        if (v->zero)
            clear(var_addr(v), v->ty);
        if (opt_debug && v->name != intern_cstr(" "))
            dwarf_var(F->sym, v->name, dw_type(v->ty), v->slot, v->param, v->boxed, node_loc(d));
        if (v->param) {
            u32 p = ir_add_param(F, ity(v->ty));
            if (v->ty->k == K_PTR && opt_alias_roots())
                F->ins[p].flags = PARAM_PTR;
            store(var_addr(v), v->ty, p);
        }
    }
    for (k = 3; k < d->n; k++) {
        lastn = d->kid[k];
        last = gen(lastn);
    }
    if (F->cur) {
        if (f->ret->k == K_REC) {
            if (lastn && lastn->ty == f->ret)
                store(sret, f->ret, last);
            else
                clear(sret, f->ret);
            ir_ret(F, 0);
        } else if (f->ret->k == K_VOID)
            ir_ret(F, 0);
        else if (lastn && lastn->ty->k != K_VOID && !is_main)
            ir_ret(F, conv(last, lastn->ty, f->ret));
        else
            ir_ret(F, zero(f->ret));
    }
}

static void gen_fn(Fn *f, int dump_ir)
{
    gen_body(f);
    ir_loc = 0;
    opt_run(F);
    if (dump_ir) {
        ir_dump(F);
        return;
    }
    arm64_gen(F, O);
    O->syms[F->sym].size = O->sec[SEC_TEXT].len - O->syms[F->sym].value;
}

/* One function as PTX: optimised as device code (mcc's ptx_one, without what a launch is known to have in common) */
static void ptx_fn(u32 sym, int entry)
{
    ptx_fact_mask = 0;
    ptx_fact_sym = sym;
    memset(ptx_fact, 0, sizeof ptx_fact);
    opt_ntid = 0;
    opt_kernel = entry;
    func_realise(F, sym);
    func_unstash(F, sym);
    opt_finish(F);
    opt_kernel = 0;
    ptx_maxntid = 0;
    ptx_cluster = 0;
    ptx_maxnreg = 0;
    opt_drop_assumes(F);
    ptx_gen(F, O, entry);
}

/* the device's half: every function put aside as written; each kernel, and what it calls, made PTX, which goes into
   the object as one module; on the host a kernel is only a name (a function that returns) */
static void gen_device(void)
{
    Fn *f;
    u32 k;
    ptx_reset();
    ptx_obj = O;
    dev_gen = 1;
    for (f = fns; f; f = f->next)
        if (!f->ext && f->state == 2) {
            gen_body(f);
            func_stash(F, 4 + 8);
        }
    dev_gen = 0;
    for (f = fns; f; f = f->next)
        if (f->kernel && f->state == 2) {
            ptx_fn(f->sym, 1);
            ir_func_reset(F);
            F->cur = ir_new_block(F);
            F->sym = f->sym;
            F->name = intern_str(f->name);
            F->ret_ty = IT_VOID;
            ir_ret(F, 0);
            arm64_gen(F, O);
            O->syms[F->sym].size = O->sec[SEC_TEXT].len - O->syms[F->sym].value;
        }
    while ((k = ptx_next_needed()) != 0) {
        if (func_stashed(k - 1))
            ptx_fn(k - 1, 0);
        else
            ptx_extern(k - 1);
    }
    ptx_finish(O);
    inline_reset(); /* (the host's code is its own: none of the device's bodies go in line there) */
}

static void gen_in_order(Fn *f, int dump_ir);

static void gen_callees(Node *n, int dump_ir)
{
    u32 k;
    if (n->fn)
        gen_in_order(n->fn, dump_ir);
    if (n->k == N_LIST)
        for (k = 0; k < n->n; k++)
            gen_callees(n->kid[k], dump_ir);
}

static void gen_in_order(Fn *f, int dump_ir)
{
    Fn *g;
    if (f->ext || f->kernel || f->state != 2 || f->sym_done) /* (a generic function's own copy is made only if it is used) */
        return;
    f->sym_done = 1;
    gen_callees(f->def, dump_ir);
    for (g = f->inst; g; g = g->inst_next) /* (a lambda's copies: called through its value) */
        gen_in_order(g, dump_ir);
    gen_fn(f, dump_ir);
}

int gen_program(Node *top, Obj *o, int dump_ir)
{
    u32 k;
    Fn *f;
    Var *v;
    int kernels = 0;
    O = o;
    F = ir_func_new();
    inline_reset();
    gpu_used = 0;
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        const char *h = head(n);
        if ((is(h, "=") || is(h, ":")) && n->var)
            gen_global(n->var, is(h, "=") ? n->kid[2] : 0);
    }
    for (v = globals; v; v = v->next)
        if (!v->made) /* (a script's: made by gl, given its value by main) */
            gen_global(v, 0);
    for (f = fns; f; f = f->next)
        kernels |= f->kernel;
    if (kernels && !dump_ir)
        gen_device();
    /* callees before their callers, so that mcc can put them in line (it inlines what it has already compiled); of a
       program, what main reaches (and what globals are given), of an object without a main every function */
    for (f = fns; f && !(f->name == intern_cstr("main") && f->state == 2 && !f->ext); f = f->next)
        ;
    if (f) {
        for (k = 0; k < top->n; k++)
            if (is(head(top->kid[k]), "=") && top->kid[k]->var)
                gen_callees(top->kid[k]->kid[2], dump_ir);
        gen_in_order(f, dump_ir);
    } else
        for (f = fns; f; f = f->next)
            gen_in_order(f, dump_ir);
    return kernels || gpu_used;
}
