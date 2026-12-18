/* The checker: resolves names, gives every node a type, infers what functions return and what variables hold.
   Variables are declared by their first assignment (x = 5) or by a type (x:i32), and live for the whole function.
   Untyped numbers (n->lit) take the type of what they meet: x:u8 + 1 is a u8. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "ml.h"

/* ---- types ---- */

#define SCALAR(k, sz) {k, sz, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
static Ty tv = SCALAR(K_VOID, 0), ti8 = SCALAR(K_INT, 1), ti16 = SCALAR(K_INT, 2), ti32 = SCALAR(K_INT, 4),
          ti64 = SCALAR(K_INT, 8), tu8 = SCALAR(K_UINT, 1), tu16 = SCALAR(K_UINT, 2), tu32 = SCALAR(K_UINT, 4),
          tu64 = SCALAR(K_UINT, 8), tf32 = SCALAR(K_FLT, 4), tf64 = SCALAR(K_FLT, 8);
Ty *t_void = &tv, *t_i8 = &ti8, *t_i16 = &ti16, *t_i32 = &ti32, *t_i64 = &ti64, *t_u8 = &tu8, *t_u16 = &tu16, *t_u32 = &tu32,
   *t_u64 = &tu64, *t_f32 = &tf32, *t_f64 = &tf64;
static Ty *derived;

static Ty *ty_derive(int k, Ty *b, u32 n)
{
    Ty *t;
    for (t = derived; t; t = t->next)
        if (t->k == k && t->b == b && t->n == n)
            return t;
    t = (Ty *)xmalloc(sizeof(Ty));
    memset(t, 0, sizeof *t);
    t->k = (u8)k;
    t->b = b;
    t->n = n;
    t->sz = (u8)(k == K_PTR ? 8 : b->sz);
    t->next = derived;
    derived = t;
    return t;
}

Ty *ty_ptr(Ty *b)
{
    return ty_derive(K_PTR, b, 0);
}

Ty *ty_fn(Ty *ret, Ty **params, u32 n)
{
    Ty *t;
    for (t = derived; t; t = t->next)
        if (t->k == K_FN && t->b == ret && t->nf == n && (n == 0 || memcmp(t->fty, params, n * sizeof(Ty *)) == 0))
            return t;
    t = (Ty *)xmalloc(sizeof(Ty));
    memset(t, 0, sizeof *t);
    t->k = K_FN;
    t->b = ret;
    t->sz = 8;
    t->nf = n;
    t->fty = (Ty **)xmalloc((n + 1) * sizeof(Ty *));
    if (n)
        memcpy(t->fty, params, n * sizeof(Ty *));
    t->next = derived;
    derived = t;
    return t;
}

Ty *ty_arr(Ty *b, u32 n)
{
    return ty_derive(K_ARR, b, n);
}

Ty *ty_slice(Ty *b)
{
    Ty *t;
    Buf nm;
    for (t = derived; t; t = t->next)
        if (t->slice && t->b == b)
            return t;
    t = (Ty *)xmalloc(sizeof(Ty));
    memset(t, 0, sizeof *t);
    t->k = K_REC;
    t->slice = 1;
    t->b = b;
    t->sz = 8;
    t->nf = 2;
    t->fname = (u32 *)xmalloc(2 * sizeof(u32));
    t->fty = (Ty **)xmalloc(2 * sizeof(Ty *));
    t->foff = (u64 *)xmalloc(2 * sizeof(u64));
    t->fname[0] = intern_cstr("p");
    t->fname[1] = intern_cstr("n");
    t->fty[0] = ty_ptr(b);
    t->fty[1] = t_i64;
    t->foff[0] = 0;
    t->foff[1] = 8;
    t->size = 16;
    t->align = 8;
    t->done = 1;
    memset(&nm, 0, sizeof nm);
    buf_put(&nm, "[]", 2);
    ty_str(b, &nm);
    buf_u8(&nm, 0);
    t->name = intern_cstr((char *)nm.p);
    buf_free(&nm);
    t->next = derived;
    derived = t;
    return t;
}

/* x86-64: the number of the register named s (rax eax ax al ... r8-r15, xmm0-15: 32 and up), or -1 */
int ml_asm_reg(const char *s)
{
    static const char *const names[4][8] = {{"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi"},
                                            {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"},
                                            {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di"},
                                            {"al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil"}};
    int k, j, n;
    for (k = 0; k < 4; k++)
        for (j = 0; j < 8; j++)
            if (strcmp(s, names[k][j]) == 0)
                return j;
    if (s[0] == 'r' && s[1] >= '0' && s[1] <= '9') {
        n = s[1] - '0';
        k = 2;
        if (s[2] >= '0' && s[2] <= '9')
            n = n * 10 + (s[k++] - '0');
        if (s[k] == 'd' || s[k] == 'w' || s[k] == 'b')
            k++;
        return !s[k] && n >= 8 && n <= 15 ? n : -1;
    }
    if (strncmp(s, "xmm", 3) == 0 && s[3] >= '0' && s[3] <= '9' && (!s[4] || (s[4] >= '0' && s[4] <= '9' && !s[5])))
        return 32 + atoi(s + 3) <= 47 ? 32 + atoi(s + 3) : -1;
    return -1;
}

/* a record made here, its fields laid out as rec lays them */
static Ty *rec_of(const char *name, const char **fn, Ty **ft, u32 nf)
{
    Ty *t = (Ty *)xmalloc(sizeof(Ty));
    u32 j;
    memset(t, 0, sizeof *t);
    t->k = K_REC;
    t->sz = 8;
    t->nf = nf;
    t->fname = (u32 *)xmalloc(nf * sizeof(u32));
    t->fty = (Ty **)xmalloc(nf * sizeof(Ty *));
    t->foff = (u64 *)xmalloc(nf * sizeof(u64));
    t->align = 1;
    for (j = 0; j < nf; j++) {
        u32 al = ty_align(ft[j]);
        t->size = (t->size + al - 1) / al * al;
        t->fname[j] = intern_cstr(fn[j]);
        t->fty[j] = ft[j];
        t->foff[j] = t->size;
        t->size += ty_size(ft[j]);
        if (al > t->align)
            t->align = al;
    }
    t->size = (t->size + t->align - 1) / t->align * t->align;
    t->done = 1;
    t->name = intern_cstr(name);
    return t;
}

/* [K]V: a hash map from K to V */
Ty *ty_map(Ty *k, Ty *v)
{
    static const char *ef[] = {"h", "k", "v"}, *mf[] = {"p", "n", "c"};
    Ty *t, *ft[3], *e;
    Buf nm;
    for (t = derived; t; t = t->next)
        if (t->map && t->b->fty[1] == k && t->b->fty[2] == v)
            return t;
    memset(&nm, 0, sizeof nm);
    buf_u8(&nm, '[');
    ty_str(k, &nm);
    buf_u8(&nm, ']');
    ty_str(v, &nm);
    buf_u8(&nm, 0);
    ft[0] = t_u64;
    ft[1] = k;
    ft[2] = v;
    {
        char *en = (char *)xmalloc(nm.len + 16);
        sprintf(en, "an entry of %s", (char *)nm.p);
        e = rec_of(en, ef, ft, 3);
        free(en);
    }
    ft[0] = ty_ptr(e);
    ft[1] = t_i64;
    ft[2] = t_i64;
    t = rec_of((char *)nm.p, mf, ft, 3);
    buf_free(&nm);
    t->map = 1;
    t->b = e;
    t->next = derived;
    derived = t;
    return t;
}

/* each lambda is a type of its own: a call of it is a call of its copy for the arguments' types */
Ty *ty_lam(Fn *tf)
{
    Ty *t = (Ty *)xmalloc(sizeof(Ty));
    char nm[64];
    memset(t, 0, sizeof *t);
    t->k = K_REC;
    t->lam = 1;
    t->lamfn = tf;
    t->sz = 8;
    t->nf = 1;
    t->fname = (u32 *)xmalloc(sizeof(u32));
    t->fty = (Ty **)xmalloc(sizeof(Ty *));
    t->foff = (u64 *)xmalloc(sizeof(u64));
    t->fname[0] = intern_cstr("e");
    t->fty[0] = ty_ptr(t_u8);
    t->foff[0] = 0;
    t->size = 8;
    t->align = 8;
    t->done = 1;
    if (strncmp(intern_str(tf->name), "__ml_fn_", 8) == 0) /* lam215_29, lam215_29_1 ...: its function's name (each copy's own) */
        sprintf(nm, "lam%.40s", intern_str(tf->name) + 8);
    else
        sprintf(nm, "lam%lu_%lu", (unsigned long)tf->def->line, (unsigned long)tf->def->col);
    t->name = intern_cstr(nm);
    return t;
}

u64 ty_size(Ty *t)
{
    return t->k == K_ARR ? t->n * ty_size(t->b) : t->k == K_REC ? t->size : t->k == K_VOID ? 1 : t->sz;
}

u32 ty_align(Ty *t)
{
    return t->k == K_ARR ? ty_align(t->b) : t->k == K_REC ? t->align : t->sz ? t->sz : 1;
}

static Ty *recs;

Ty *rec_find(u32 name)
{
    Ty *t;
    for (t = recs; t; t = t->next)
        if (t->name == name)
            return t;
    return 0;
}

int ty_field(Ty *r, u32 name)
{
    u32 k;
    for (k = 0; k < r->nf; k++)
        if (r->fname[k] == name)
            return (int)k;
    return -1;
}

int ty_isint(Ty *t)
{
    return t->k == K_INT || t->k == K_UINT;
}

int ty_isnum(Ty *t)
{
    return ty_isint(t) || t->k == K_FLT;
}

void ty_str(Ty *t, Buf *b)
{
    char tmp[32];
    switch (t->k) {
    case K_VOID: buf_put(b, "v", 1); break;
    case K_INT: sprintf(tmp, "i%d", t->sz * 8); buf_put(b, tmp, strlen(tmp)); break;
    case K_UINT: sprintf(tmp, "u%d", t->sz * 8); buf_put(b, tmp, strlen(tmp)); break;
    case K_FLT: sprintf(tmp, "f%d", t->sz * 8); buf_put(b, tmp, strlen(tmp)); break;
    case K_PTR: buf_put(b, "*", 1); ty_str(t->b, b); break;
    case K_ARR: sprintf(tmp, "[%lu]", (unsigned long)t->n); buf_put(b, tmp, strlen(tmp)); ty_str(t->b, b); break;
    case K_REC: buf_put(b, intern_str(t->name), strlen(intern_str(t->name))); break;
    case K_FN: {
        u32 k;
        buf_put(b, "fn(", 3);
        for (k = 0; k < t->nf; k++) {
            if (k)
                buf_u8(b, ' ');
            ty_str(t->fty[k], b);
        }
        buf_u8(b, ')');
        ty_str(t->b, b);
        break;
    }
    }
}

static const char *tyname(Ty *t)
{
    static char out[4][64];
    static int k;
    Buf b;
    memset(&b, 0, sizeof b);
    ty_str(t, &b);
    buf_u8(&b, 0);
    k = (k + 1) & 3;
    strncpy(out[k], (char *)b.p, 63);
    out[k][63] = 0;
    buf_free(&b);
    return out[k];
}

/* whether n is written as a type (and not an expression) */
int is_type(Node *n)
{
    static const char *const names[] = {"i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "f32", "f64", "i", "u", "f",
                                        "v", "b", 0};
    int k;
    if (n->k == N_SYM) {
        for (k = 0; names[k]; k++)
            if (is_sym(n, names[k]))
                return 1;
        return rec_find(n->sym) != 0;
    }
    if (n->k != N_LIST || n->n < 2 || n->kid[0]->k != N_SYM)
        return 0;
    if (is_sym(n->kid[0], "*") && n->n == 2)
        return is_type(n->kid[1]);
    if (is_sym(n->kid[0], "[]"))
        return n->n == 2 ? is_type(n->kid[1]) : n->n == 3 && (n->kid[1]->k == N_INT || is_type(n->kid[1])) && is_type(n->kid[2]);
    return is_sym(n->kid[0], "fn") && n->n == 3 && n->kid[1]->k == N_LIST && is_type(n->kid[2]);
}

Ty *ml_type(Node *n)
{
    static const struct { const char *s; Ty **t; } names[] = {
        {"i8", &t_i8}, {"i16", &t_i16}, {"i32", &t_i32}, {"i64", &t_i64}, {"u8", &t_u8}, {"u16", &t_u16},
        {"u32", &t_u32}, {"u64", &t_u64}, {"f32", &t_f32}, {"f64", &t_f64}, {"i", &t_i64}, {"u", &t_u64},
        {"f", &t_f64}, {"v", &t_void}, {"b", &t_u8}, {0, 0}};
    int k;
    if (n->k == N_SYM) {
        Ty *r = rec_find(n->sym);
        for (k = 0; names[k].s; k++)
            if (is_sym(n, names[k].s))
                return *names[k].t;
        if (r)
            return r;
        ml_error(n, "unknown type '%s'", intern_str(n->sym));
    }
    if (n->k == N_LIST && n->n == 2 && is_sym(n->kid[0], "*"))
        return ty_ptr(ml_type(n->kid[1]));
    if (n->k == N_LIST && n->n == 3 && is_sym(n->kid[0], "fn") && n->kid[1]->k == N_LIST) {
        Ty *ps[64], *r = ml_type(n->kid[2]);
        u32 j;
        if (n->kid[1]->n > 64)
            ml_error(n, "too many parameters");
        for (j = 0; j < n->kid[1]->n; j++) {
            ps[j] = ml_type(n->kid[1]->kid[j]);
            if (ps[j]->k == K_VOID || ps[j]->k == K_ARR)
                ml_error(n->kid[1]->kid[j], "a parameter of that type");
        }
        return ty_fn(r, ps, n->kid[1]->n);
    }
    if (n->k == N_LIST && n->n == 2 && is_sym(n->kid[0], "[]")) {
        Ty *e = ml_type(n->kid[1]);
        if (e->k == K_VOID || (e->k == K_REC && !e->done))
            ml_error(n, "a slice of %s", e->k == K_VOID ? "v" : "a record not yet complete");
        return ty_slice(e);
    }
    if (n->k == N_LIST && n->n == 3 && is_sym(n->kid[0], "[]") && n->kid[1]->k == N_INT) {
        Ty *e = ml_type(n->kid[2]);
        if (e->k == K_VOID || (e->k == K_REC && !e->done))
            ml_error(n, "an array of %s", e->k == K_VOID ? "v" : "a record not yet complete");
        return ty_arr(e, (u32)n->kid[1]->i);
    }
    if (n->k == N_LIST && n->n == 3 && is_sym(n->kid[0], "[]")) { /* [K]V */
        Ty *k = ml_type(n->kid[1]), *v = ml_type(n->kid[2]);
        if (k->k == K_VOID || k->k == K_ARR || (k->k == K_REC && !k->slice))
            ml_error(n->kid[1], "a map's key is a number, a pointer or a slice, not %s", tyname(k));
        if (v->k == K_VOID || (v->k == K_REC && !v->done))
            ml_error(n->kid[2], "a map of %s", v->k == K_VOID ? "v" : "a record not yet complete");
        return ty_map(k, v);
    }
    ml_error(n, "a type expected");
    return 0;
}

/* The type two values meet in (arithmetic, comparison, the arms of ?). An untyped number gives way. */
Ty *ty_unify(Ty *a, int la, Ty *b, int lb)
{
    if (a->k == K_ARR)
        a = ty_ptr(a->b);
    if (b->k == K_ARR)
        b = ty_ptr(b->b);
    if (a == b)
        return a;
    if (a->k == K_VOID || b->k == K_VOID)
        return t_void;
    if (ty_isnum(a) && ty_isnum(b)) {
        if (la != lb) {
            Ty *l = la ? a : b, *o = la ? b : a;
            return l->k == K_FLT && o->k != K_FLT ? l : o;
        }
        if (a->k == K_FLT || b->k == K_FLT) {
            if (a->k == K_FLT && b->k == K_FLT)
                return a->sz >= b->sz ? a : b;
            return a->k == K_FLT ? a : b;
        }
        if (a->sz != b->sz)
            return a->sz > b->sz ? a : b;
        return a->k == K_UINT ? a : b;
    }
    if ((a->k == K_FN && (ty_isint(b) || b->k == K_PTR)) || (b->k == K_FN && (ty_isint(a) || a->k == K_PTR)))
        return a->k == K_FN ? a : b;
    if (a->k == K_PTR && ty_isint(b))
        return a;
    if (b->k == K_PTR && ty_isint(a))
        return b;
    if (a->k == K_PTR && b->k == K_PTR)
        return a;
    return t_void;
}

/* ---- names ---- */

static Var *var_find(Fn *f, u32 name);
static Var *var_new(Var **list, u32 name, Ty *t);

/* name in f; in a lambda, a variable of the function around it (or around that) is captured: a variable of the
   lambda's own that the closure's env points to */
static Var *lookup(Fn *f, u32 name)
{
    Var *v = var_find(f, name), *ov;
    if (v || !f || !f->lambda || !f->outer)
        return v;
    ov = lookup(f->outer, name);
    if (!ov || ov->global)
        return ov;
    {
        Fn *tf = f->of ? f->of : f; /* (the env is the lambda's, as written: one for all its copies) */
        u32 k;
        for (k = 0; k < tf->ncapv && tf->capv[k] != ov; k++)
            ;
        if (k == tf->ncapv) {
            tf->capv = (Var **)xrealloc(tf->capv, (k + 1) * sizeof(Var *));
            tf->capv[tf->ncapv++] = ov;
        }
        v = var_new(&f->vars, name, ov->ty);
        v->cap = 1;
        v->capof = ov;
        v->capi = k;
        f->ncap++;
    }
    return v;
}

Fn *fns;
Var *globals;

/* the function a name means in the file being checked (fn_file): its own, else one of a file it uses, else any */
static u32 fn_file = 0xffff;

static Fn *fn_any(u32 name)
{
    Fn *f;
    for (f = fns; f; f = f->next)
        if (f->name == name)
            return f;
    return 0;
}

Fn *fn_find(u32 name)
{
    Fn *f, *seen = 0, *any = 0;
    for (f = fns; f; f = f->next)
        if (f->name == name) {
            if (!f->shared || fn_file == 0xffff || f->file == fn_file)
                return f;
            if (!seen && ml_deps[fn_file][f->file >> 3] >> (f->file & 7) & 1)
                seen = f;
            if (!any)
                any = f;
        }
    return seen ? seen : any;
}

static Var *var_find(Fn *f, u32 name)
{
    Var *v;
    for (v = f ? f->vars : 0; v; v = v->next)
        if (v->name == name)
            return v;
    for (v = globals; v; v = v->next) /* (its own file's first) */
        if (v->name == name && f && f->def && f->def->file == v->file)
            return v;
    for (v = globals; v; v = v->next)
        if (v->name == name && (!f || !f->def || f->def->file == v->file || ml_deps[f->def->file][v->file >> 3] >> (v->file & 7) & 1))
            return v; /* (a function sees the globals of its file and of what that uses, not of what uses it) */
    return 0;
}

/* the global of a name a file defines */
static Var *glob_in(u32 name, u32 file)
{
    Var *v;
    for (v = globals; v; v = v->next)
        if (v->name == name && v->file == file)
            return v;
    return 0;
}

static Var *var_new(Var **list, u32 name, Ty *t)
{
    Var *v = (Var *)xmalloc(sizeof(Var)), **pp = list;
    memset(v, 0, sizeof *v);
    v->name = name;
    v->ty = t;
    while (*pp)
        pp = &(*pp)->next;
    *pp = v; /* in order: parameters first */
    return v;
}

static const char *const keywords[] = {"fn", "ext", "do", "?", "@", "^", "br", "co", "pr", "sz", "rec", "mac", "gpu", "go", "sync",
                                       "xadd", "gm", "sh", "fm", "mk", "gl", "hs", "ar", "as", 0};

/* in a kernel: threadIdx, blockIdx, blockDim, gridDim (x y z each), and i = blockIdx * blockDim + threadIdx */
static const char *const specials[] = {"tx", "ty", "tz", "bx", "by", "bz", "dx", "dy", "dz", "gx", "gy", "gz", "ix", "iy", "iz", 0};

/* a function a new variable of its name would hide: not one of a library's (std's all, top ...), which the
   program's own variables may take the name of, as x = ... does */
static int fn_here(u32 sym)
{
    Fn *f = fn_find(sym);
    return f && (f->file <= 1 || f->file == fn_file);
}

static int is_keyword(u32 sym)
{
    int k;
    for (k = 0; keywords[k]; k++)
        if (strcmp(intern_str(sym), keywords[k]) == 0)
            return 1;
    return 0;
}

/* how far apart two names are: edits of one letter (Levenshtein), at most 3 */
static int name_dist(const char *a, const char *b)
{
    int d[33][33], i, j, la = (int)strlen(a), lb = (int)strlen(b);
    if (la > 32 || lb > 32 || la - lb > 3 || lb - la > 3)
        return 99;
    for (i = 0; i <= la; i++)
        d[i][0] = i;
    for (j = 0; j <= lb; j++)
        d[0][j] = j;
    for (i = 1; i <= la; i++)
        for (j = 1; j <= lb; j++) {
            int m = d[i - 1][j - 1] + (a[i - 1] != b[j - 1]);
            if (d[i - 1][j] + 1 < m)
                m = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < m)
                m = d[i][j - 1] + 1;
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && d[i - 2][j - 2] + 1 < m)
                m = d[i - 2][j - 2] + 1; /* two letters swapped */
            d[i][j] = m;
        }
    return d[la][lb];
}

void ml_undefined(const char *name)
{
    Fn *f, *g;
    const char *best = 0;
    int bd = 99, k, lim = strlen(name) <= 3 ? 1 : 2;
    for (f = fns; f; f = f->next)
        if (f->ext && f->call1 && strcmp(intern_str(f->name), name) == 0)
            break;
    if (!f)
        return;
    for (g = fns; g; g = g->next) {
        const char *s = intern_str(g->name);
        int d;
        if (g->call1 || g->lambda || g->of || s[0] == '_' || g->file == 0)
            continue;
        /* (of two as near: the one of the same first letter, then of the file calling it) */
        d = name_dist(name, s) * 4 + (s[0] != name[0]) * 2 + (g->file != f->call1->file);
        if (d < bd)
            bd = d, best = s;
    }
    for (k = 0; keywords[k]; k++) {
        int d = name_dist(name, keywords[k]) * 4 + (keywords[k][0] != name[0]) * 2 + 1;
        if (d < bd)
            bd = d, best = keywords[k];
    }
    if (best && (bd / 4 <= 1 || (bd / 4 <= lim && bd % 4 < 2))) /* (two apart: of the same first letter) */
        ml_error(f->call1, "'%s' is not defined: '%s'?", name, best);
    ml_error(f->call1, "'%s' is not defined (nor a function of C's)", name);
}

/* ---- expressions ---- */

typedef struct Cx {
    Fn *fn;
    int loop;
} Cx;

static Ty *chk(Cx *c, Node *n);
static Node *ty_node(Node *at, Ty *t);
static Ty *elementwise(Cx *c, Node *n, const char *h, int inplace);
static int ew_of(Cx *c, Node *e);
static Fn *ew_fn(Cx *c, Node *e);
static int ew_ix(Node *e);
static int is_text(Cx *c, Node *n);
static Ty *destructure(Cx *c, Node *n);
static Ty *num_rec(Ty *t);
static Ty *rec_arith(Cx *c, Node *n, const char *h);
static int ew_form(Cx *c, Node *e);
static Ty *ew_sum(Cx *c, Node *n);
static void map_decl(Cx *c, Node *l, Node *r);
static Fn *outermost(Fn *f);
static Var *made_var(Cx *c, u32 sym, Ty *t);
static u32 gd_name[256], gd_file[256], ngd; /* the names gd made globals (when they are made), and their files */
static Ty *ew_sty(Cx *c, Node *a);
static Ty *fn_ret(Fn *f);
static Fn *fn_add(u32 name, Node *at);
static void declare_params(Fn *f, Node *list, u32 from, int is_ext);

static u32 ew_count;

static Node *ew_sym(Node *at, const char *s, u32 k)
{
    char b[32];
    sprintf(b, s, (unsigned)k);
    return node_sym(b, at->line, at->col);
}

static const char *head(Node *n)
{
    return n->k == N_LIST && n->n && n->kid[0]->k == N_SYM ? intern_str(n->kid[0]->sym) : 0;
}

/* (h a b), (h a): a form made here, at n's place */
static Node *form(Node *at, const char *h, Node *a, Node *b)
{
    Node *l = node_list(at->line, at->col);
    l->file = at->file;
    node_add(l, node_sym(h, at->line, at->col));
    if (a)
        node_add(l, a);
    if (b)
        node_add(l, b);
    return l;
}

/* "text" as a []u8: "text"[0..4] */
static Node *str_slice(Node *s)
{
    Node *r = form(s, "..", node_new(N_INT, s->line, s->col), node_new(N_INT, s->line, s->col));
    r->kid[2]->i = s->n;
    return form(s, "[]", s, r);
}

static Ty *set(Node *n, Ty *t, int lit)
{
    n->ty = t;
    n->lit = (u8)lit;
    return t;
}

static void need_value(Node *n)
{
    if (n->ty->k == K_VOID)
        ml_error(n, "this has no value");
}

static void need_int(Node *n)
{
    if (!ty_isint(n->ty))
        ml_error(n, "an integer expected, not %s", tyname(n->ty));
}

static Ty *declared_type(Node *val)
{
    if (val->ty->k == K_VOID)
        ml_error(val, "this has no value to give a variable");
    if (val->lit)
        return val->ty->k == K_FLT ? t_f64 : t_i64;
    if (val->k == N_STR) /* s = "text": a []u8 */
        return ty_slice(t_u8);
    return val->ty;
}

Ty *node_aty(Node *n)
{
    if (n->k == N_STR) /* "text": its bytes, [N]u8 (to C, a *u8) */
        return ty_arr(t_u8, n->n);
    if (n->k == N_SYM && n->var && n->var->ty->k == K_ARR)
        return n->var->ty;
    if (n->k == N_LIST && n->n == 3 && n->op == 1 && is_sym(n->kid[0], ".") && n->kid[1]->ty) {
        Ty *r = n->kid[1]->ty->k == K_PTR ? n->kid[1]->ty->b : n->kid[1]->ty;
        if (r->k == K_REC && n->i < r->nf && r->fty[n->i]->k == K_ARR)
            return r->fty[n->i];
    }
    return n->ty;
}

static Fn *instance_of(Fn *f, Ty **ts, Node *at);
static Ty *fn_ret(Fn *f);
static u32 decl_name(Node *n, Ty **t, Ty *dflt);

static void can_assign(Node *at, Ty *to, Ty *from)
{
    if (to->slice && from == at->ty)
        from = node_aty(at);
    if (to == ty_slice(t_u8) && from == ty_ptr(t_u8) && fn_find(intern_cstr("_cs"))) { /* a C string as a slice: (_cs p) */
        Node *p = node_new(N_INT, at->line, at->col);
        *p = *at;
        at->k = N_LIST;
        at->n = 0;
        at->kid = 0;
        at->var = 0;
        at->op = at->paren = 0;
        node_add(at, node_sym("_cs", at->line, at->col));
        node_add(at, p);
        at->fn = fn_find(intern_cstr("_cs"));
        at->ty = to;
        at->lit = 0;
        return;
    }
    if (from->lam && to->k == K_FN) {
        /* a lambda where a function's address is wanted: its copy for those parameters, which must capture nothing */
        Fn *g;
        if (to->nf != from->lamfn->nparams)
            ml_error(at, "this lambda takes %lu parameters, %s %lu", (unsigned long)from->lamfn->nparams, tyname(to),
                     (unsigned long)to->nf);
        g = instance_of(from->lamfn, to->fty, at);
        if (fn_ret(g) != to->b && to->b->k != K_VOID)
            ml_error(at, "this lambda gives %s, %s wants %s", tyname(fn_ret(g)), tyname(to), tyname(to->b));
        if (g->ncap)
            ml_error(at, "a lambda that uses the variables around it is not a function's address (%s): give it to an untyped "
                         "parameter", tyname(to));
        return;
    }
    if (to->k == K_ARR) { /* an array is copied, from one of its own type */
        if (from != to && node_aty(at) != to)
            ml_error(at, "%s cannot become %s", tyname(node_aty(at)), tyname(to));
        return;
    }
    if (from->k == K_VOID)
        ml_error(at, "this has no value");
    if (to->k == K_FN || from->k == K_FN) {
        if (to == from || (to->k == K_FN && (from->k == K_PTR || ty_isint(from))) || (from->k == K_FN && to->k == K_PTR))
            return;
        ml_error(at, "%s cannot become %s", tyname(from), tyname(to));
    }
    if (to->k == K_PTR && from == ty_slice(t_u8) && (to->b == t_u8 || to->b == t_i8 || to->b == t_void))
        return; /* text where C wants a *u8: its bytes (a literal's end in a 0) */
    if (to->k == K_REC || from->k == K_REC) {
        if (to->slice && from->k == K_ARR && from->b == to->b)
            return; /* an array becomes a slice of all of it */
        if (to != from)
            ml_error(at, "%s cannot become %s", tyname(from), tyname(to));
        return;
    }
    if ((ty_isnum(to) || to->k == K_PTR) && (ty_isnum(from) || from->k == K_PTR || from->k == K_ARR)) {
        if ((to->k == K_PTR && from->k == K_FLT) || (to->k == K_FLT && (from->k == K_PTR || from->k == K_ARR)) ||
            (ty_isnum(to) && at && node_aty(at) && node_aty(at)->k == K_ARR)) /* (x = "a", x a number: an array is not one) */
            ml_error(at, "%s cannot become %s",
                     at && at->k == N_STR ? "text" : tyname(at && node_aty(at) && node_aty(at)->k == K_ARR ? node_aty(at) : from),
                     tyname(to));
        return;
    }
    ml_error(at, "%s cannot become %s", tyname(from), tyname(to));
}

static int is_lvalue(Node *n)
{
    const char *h = head(n);
    if (n->k == N_SYM)
        return n->var && n->var->ty->k != K_ARR;
    if (h && strcmp(h, ".") == 0)
        return !n->op;
    return h && ((strcmp(h, "*") == 0 && n->n == 2) || strcmp(h, "[]") == 0);
}

/* a list that cannot be a call or a form: its head is a number, a variable or a list; (gx gy) in go's shape */
static int is_dims(Cx *c, Node *d)
{
    Node *h;
    if (d->k != N_LIST || !d->n)
        return 0;
    h = d->kid[0];
    return h->k == N_INT || h->k == N_LIST || (h->k == N_SYM && !h->op && var_find(c->fn, h->sym) && !fn_find(h->sym));
}

/* (@ x s body...) is a loop over the elements of s when x is a name that is not a function's and s is plainly an
   array or a slice: a variable of one, a[lo..hi] or a[], or anything when x is not yet a variable (a while loop
   on an unknown name could not be right) */
static int is_each(Cx *c, Node *n)
{
    Node *x = n->kid[1], *s = n->n > 2 ? n->kid[2] : 0;
    Var *v;
    if (!s || x->k != N_SYM || fn_find(x->sym) || is_keyword(x->sym))
        return 0;
    if (!var_find(c->fn, x->sym) || var_find(c->fn, x->sym)->each)
        return 1;
    if (s->k == N_SYM && (v = var_find(c->fn, s->sym)) != 0)
        return v->ty->k == K_ARR || v->ty->slice || v->ty->map;
    if (head(s) && strcmp(head(s), "[]") == 0 && s->n == 3 && !(head(s->kid[2]) && strcmp(head(s->kid[2]), "..") == 0)) {
        /* a[i], which as a while's body would do nothing: over it when it holds what x is */
        Ty *t;
        chk(c, s);
        t = node_aty(s);
        return (t->k == K_ARR || t->slice) && t->b == var_find(c->fn, x->sym)->ty;
    }
    return head(s) && strcmp(head(s), "[]") == 0 &&
           (s->n == 2 || (s->n == 3 && head(s->kid[2]) && strcmp(head(s->kid[2]), "..") == 0));
}

static Ty *fn_type(Fn *f)
{
    return ty_fn(fn_ret(f), f->pty, f->nparams);
}

static void check_fn(Fn *f);
static void declare_params(Fn *f, Node *list, u32 from, int is_ext);

/* a name for a type, of letters, digits and _ */
static void ty_mangle(Ty *t, Buf *b)
{
    Buf s;
    size_t k;
    memset(&s, 0, sizeof s);
    ty_str(t, &s);
    for (k = 0; k < s.len; k++) {
        u8 ch = s.p[k];
        buf_u8(b, ch == '*' ? 'p' : ch == '[' ? 'a' : ch == ']' ? '_' : (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') ||
                   (ch >= 'A' && ch <= 'Z') || ch == '_' ? ch : '_');
    }
    buf_free(&s);
}

/* The copy of the generic f for the types of the arguments of the call n: f itself when every untyped parameter
   gets an i64, else one made (once) from f's definition as written, with those types, named f__T1_T2 */
/* The copy of the generic f for the parameters' types ts: f itself when they are its own, else one made (once)
   from f's definition as written, with those types, named f__T1_T2 */
static Fn *instance_of(Fn *f, Ty **ts, Node *at)
{
    Fn *g;
    u32 k;
    int same = 1;
    Buf nm;
    Node *d;
    for (k = 0; k < f->nparams; k++)
        same &= ts[k] == f->pty[k];
    if (same) {
        f->used = 1;
        return f;
    }
    for (g = f->inst; g; g = g->inst_next)
        if (memcmp(g->pty, ts, f->nparams * sizeof(Ty *)) == 0)
            return g;
    memset(&nm, 0, sizeof nm);
    buf_put(&nm, intern_str(f->name), strlen(intern_str(f->name)));
    if (f->shared) {
        char fb[16];
        sprintf(fb, "$%u", (unsigned)f->file);
        buf_put(&nm, fb, strlen(fb));
    }
    buf_put(&nm, "_", 1);
    for (k = 0; k < f->nparams; k++) {
        buf_u8(&nm, '_');
        ty_mangle(ts[k], &nm);
    }
    buf_u8(&nm, 0);
    d = node_copy(f->def);
    g = fn_add(intern_cstr((char *)nm.p), at);
    buf_free(&nm);
    g->def = d;
    g->file = f->file;
    g->ret = f->ret_said ? f->ret : 0;
    g->ret_said = f->ret_said;
    g->lambda = f->lambda;
    g->kernel = f->kernel;
    g->outer = f->outer;
    g->of = f;
    g->made_at = at;
    declare_params(g, d->kid[2], 0, 0);
    for (k = 0; k < f->nparams; k++) {
        Var *v;
        g->pty[k] = ts[k];
        for (v = g->vars; v; v = v->next)
            if (v->param && v->name == g->pname[k])
                v->ty = ts[k];
    }
    g->inst_next = f->inst;
    f->inst = g;
    return g;
}

/* ... for the arguments of the call n: an untyped parameter takes its argument's type (an untyped number: i64 or
   f64; an array: a slice of all of it) */
static Fn *instance_args(Fn *f, Node **args, Node *at)
{
    Ty *ts[64];
    u32 k;
    if (f->nparams > 64)
        ml_error(at, "a generic function of more than 64 parameters");
    for (k = 0; k < f->nparams; k++) {
        Node *a = args[k];
        ts[k] = f->pty[k];
        if (f->untyped >> k & 1) {
            ts[k] = a->lit ? (a->ty->k == K_FLT ? t_f64 : t_i64) : a->ty;
            if (node_aty(a)->k == K_ARR) /* an array: a slice of all of it, its length with it (a kernel: its address) */
                ts[k] = f->kernel ? ty_ptr(node_aty(a)->b) : ty_slice(node_aty(a)->b);
            if (ts[k]->k == K_VOID)
                ml_error(a, "this has no value");
            if (f->kernel && ts[k]->k == K_REC)
                ml_error(a, "a kernel takes numbers and pointers, not %s", tyname(ts[k]));
        }
    }
    return instance_of(f, ts, at);
}

static Fn *instance(Fn *f, Node *n)
{
    return instance_args(f, n->kid + 1, n);
}

static Ty *chk_call(Cx *c, Node *n)
{
    Fn *f = fn_find(n->kid[0]->sym);
    u32 k;
    if (f && f->kernel)
        ml_error(n, "'%s' is a kernel: go %s grid block args...", intern_str(f->name), intern_str(f->name));
    if (!f) {
        /* a function of C's not declared: it takes what it is given and returns an int, as in C89 */
        f = (Fn *)xmalloc(sizeof(Fn));
        memset(f, 0, sizeof *f);
        f->name = n->kid[0]->sym;
        f->ext = f->variadic = 1;
        f->ret = t_i32;
        f->state = 2;
        f->call1 = n->kid[0];
        f->next = fns;
        fns = f;
    }
    n->fn = f;
    if (n->n - 1 < f->nparams || (n->n - 1 > f->nparams && !f->variadic))
        ml_error(n, "'%s' takes %lu argument%s, not %lu", intern_str(f->name), (unsigned long)f->nparams,
                 f->nparams == 1 ? "" : "s", (unsigned long)(n->n - 1));
    for (k = 1; k < n->n; k++) {
        chk(c, n->kid[k]);
        need_value(n->kid[k]);
    }
    if (f->untyped)
        n->fn = f = instance(f, n);
    for (k = 1; k < n->n; k++)
        if (k - 1 < f->nparams)
            can_assign(n->kid[k], f->pty[k - 1], n->kid[k]->ty);
    return set(n, fn_ret(f), 0);
}

static Ty *chk_list(Cx *c, Node *n)
{
    const char *h = head(n);
    u32 k, na = n->n - 1;
    if (!n->n)
        ml_error(n, "() is nothing");
    {
        /* a call through a function's address: cb(x), s.f(x), table[i](x) */
        Var *v = n->kid[0]->k == N_SYM ? lookup(c->fn, n->kid[0]->sym) : 0;
        if (!h || (v && (v->ty->k == K_FN || v->ty->lam))) {
            Ty *ft = chk(c, n->kid[0]);
            if (ft->lam) { /* a lambda: its copy for these arguments, called as itself */
                Fn *g;
                if (na != ft->lamfn->nparams)
                    ml_error(n, "this lambda takes %lu argument%s, not %lu", (unsigned long)ft->lamfn->nparams,
                             ft->lamfn->nparams == 1 ? "" : "s", (unsigned long)na);
                for (k = 1; k < n->n; k++) {
                    chk(c, n->kid[k]);
                    need_value(n->kid[k]);
                }
                g = instance(ft->lamfn, n);
                for (k = 1; k < n->n; k++)
                    can_assign(n->kid[k], g->pty[k - 1], n->kid[k]->ty);
                n->fn = g;
                n->op = 2;
                return set(n, fn_ret(g), 0);
            }
            if (ft->k != K_FN)
                ml_error(n, "only a function or a function's address can be called, not %s", tyname(ft));
            if (na != ft->nf)
                ml_error(n, "%s takes %lu argument%s, not %lu", tyname(ft), (unsigned long)ft->nf, ft->nf == 1 ? "" : "s",
                         (unsigned long)na);
            for (k = 1; k < n->n; k++) {
                chk(c, n->kid[k]);
                can_assign(n->kid[k], ft->fty[k - 1], n->kid[k]->ty);
            }
            n->op = 2;
            return set(n, ft->b, 0);
        }
    }
    /* ---- forms ---- */
    if (strcmp(h, "do") == 0) {
        Ty *t = t_void;
        int lit = 0;
        for (k = 1; k < n->n; k++) {
            t = chk(c, n->kid[k]);
            lit = n->kid[k]->lit;
        }
        return set(n, t, lit);
    }
    if (strcmp(h, "?") == 0) {
        /* (? c1 v1 c2 v2 ... [else]): a value only if there is an else and every arm has one */
        Ty *t = 0;
        int lit = 1;
        if (na < 2)
            ml_error(n, "? needs a condition and a value");
        for (k = 1; k + 1 < n->n; k += 2) {
            const char *ch = head(n->kid[k]);
            if (k > 1 && ch && (strcmp(ch, "^") == 0 || strcmp(ch, "@") == 0 || strcmp(ch, "pr") == 0 ||
                                (ch[0] && ch[strlen(ch) - 1] == '=' && strcmp(ch, "==") && strcmp(ch, "!=") &&
                                 strcmp(ch, "<=") && strcmp(ch, ">="))))
                ml_error(n->kid[k], "this is read as a condition (? c a c2 b ...): for a block of lines under '?', end its "
                                    "line with ':'");
            chk(c, n->kid[k]);
            need_value(n->kid[k]);
            chk(c, n->kid[k + 1]);
        }
        if (na % 2 == 0)
            return set(n, t_void, 0);
        chk(c, n->kid[na]);
        for (k = 2; k <= na + 1; k += 2) {
            Node *v = n->kid[k <= na ? k : na];
            t = t ? ty_unify(t, lit, v->ty, v->lit) : v->ty;
            lit = lit && v->lit;
        }
        if (t->k == K_VOID) { /* a record, and 0 for the record of zeros: ? s.n s[0] 0 */
            Ty *r = 0;
            int ok = 1;
            for (k = 2; k <= na + 1; k += 2) {
                Node *v = n->kid[k <= na ? k : na];
                if (v->ty->k == K_REC && (!r || r == v->ty))
                    r = v->ty;
                else if (!(v->k == N_INT && v->i == 0))
                    ok = 0;
            }
            if (r && ok) {
                for (k = 2; k <= na + 1; k += 2) {
                    Node *v = n->kid[k <= na ? k : na];
                    if (v->k == N_INT) {
                        v->k = N_LIST;
                        v->n = 0;
                        v->kid = 0;
                        node_add(v, ty_node(v, r));
                        chk(c, v);
                    }
                }
                t = r;
            }
        }
        return set(n, t, lit && t->k != K_VOID);
    }
    if (strcmp(h, "@") == 0) {
        if (na < 1)
            ml_error(n, "@ needs a condition");
        c->loop++;
        if (na >= 2 && n->kid[1]->k == N_SYM && head(n->kid[2]) && strcmp(head(n->kid[2]), "..") == 0 &&
            (n->kid[2]->n == 3 || n->kid[2]->n == 4)) {
            Node *r = n->kid[2], *i = n->kid[1];
            Ty *t;
            if (r->n == 3 && head(r->kid[1]) && strcmp(head(r->kid[1]), "..") == 0 && r->kid[1]->n == 3) {
                /* a..b..s, read as ((a..b)..s): from a below b by s, (.. a b s) */
                Node *ab = r->kid[1], *s = r->kid[2];
                r->kid[1] = ab->kid[1];
                r->kid[2] = ab->kid[2];
                node_add(r, s);
            }
            if (r->n == 4) {
                chk(c, r->kid[3]);
                need_int(r->kid[3]);
            }
            chk(c, r->kid[1]);
            chk(c, r->kid[2]);
            need_int(r->kid[1]);
            need_int(r->kid[2]);
            t = ty_unify(r->kid[1]->ty, r->kid[1]->lit, r->kid[2]->ty, r->kid[2]->lit);
            if (r->kid[1]->lit && r->kid[2]->lit)
                t = t_i64;
            set(r, t, 0);
            i->var = var_find(c->fn, i->sym);
            if (!i->var)
                i->var = var_new(&c->fn->vars, i->sym, t);
            if (!ty_isint(i->var->ty))
                ml_error(i, "'%s' is %s, not an integer", intern_str(i->sym), tyname(i->var->ty));
            set(i, i->var->ty, 0);
            for (k = 3; k < n->n; k++)
                chk(c, n->kid[k]);
        } else if (n->i == 1 || is_each(c, n)) {
            /* @ x s body: x each element of the array or slice s; x is new here */
            Node *x = n->kid[1];
            Ty *t;
            chk(c, n->kid[2]);
            t = node_aty(n->kid[2]);
            if (t->map) { /* @ e d: e each entry of the map d (a copy), e.k and e.v: d.p[0..d.c], the free places skipped */
                Node *d = n->kid[2], *r = form(d, "..", node_new(N_INT, d->line, d->col), form(d, ".", d, node_sym("c", d->line, d->col)));
                n->kid[2] = form(d, "[]", form(d, ".", d, node_sym("p", d->line, d->col)), r);
                node_add(n, 0);
                for (k = n->n - 1; k > 3; k--)
                    n->kid[k] = n->kid[k - 1];
                n->kid[3] = form(d, "?", form(d, "!", form(d, ".", x, node_sym("h", d->line, d->col)), 0), form(d, "co", 0, 0));
                chk(c, n->kid[2]);
                t = node_aty(n->kid[2]);
            }
            if (t->k != K_ARR && !t->slice) {
                if (!var_find(c->fn, x->sym))
                    ml_error(x, "'%s' is not defined (and to loop over it, %s is not an array or a slice)", intern_str(x->sym), tyname(t));
                ml_error(n->kid[2], "@ x s: s is %s, not an array or a slice", tyname(t));
            }
            n->i = 1;
            x->var = var_find(c->fn, x->sym);
            if (x->var && x->var->each && x->var->ty != t->b) {
                x->var->name = intern_cstr(" "); /* (the uses before are of it already) */
                x->var = 0;
            }
            if (!x->var) {
                x->var = var_new(&c->fn->vars, x->sym, t->b);
                x->var->each = 1;
            }
            can_assign(x, x->var->ty, t->b);
            set(x, x->var->ty, 0);
            for (k = 3; k < n->n; k++)
                chk(c, n->kid[k]);
        } else {
            chk(c, n->kid[1]);
            need_value(n->kid[1]);
            for (k = 2; k < n->n; k++)
                chk(c, n->kid[k]);
        }
        c->loop--;
        return set(n, t_void, 0);
    }
    if (strcmp(h, "^") == 0 && na <= 1) {
        Fn *f = c->fn;
        if (na == 1) {
            Ty *t = chk(c, n->kid[1]);
            need_value(n->kid[1]);
            if (!f->ret_said)
                f->rets = f->rets ? ty_unify(f->rets, 0, n->kid[1]->lit ? declared_type(n->kid[1]) : t, 0) : declared_type(n->kid[1]);
            else if (f->ret->k != K_VOID)
                can_assign(n->kid[1], f->ret, t);
        }
        f->has_ret = 1;
        return set(n, t_void, 0);
    }
    if (strcmp(h, "br") == 0 || strcmp(h, "co") == 0) {
        if (!c->loop)
            ml_error(n, "'%s' outside a loop", h);
        return set(n, t_void, 0);
    }
    if (strcmp(h, "as") == 0) {
        /* as T "template" operands...: inline assembly of the host (x86-64, AT&T, GNU's template: %0 is the result
           when T is not v, the operands %1 ...; %% a %); e:rax puts an operand in a register, T:rax the result;
           "~rcx" (after the template) says it changes rcx. Always kept, as asm volatile is. */
        Node *tn = n->kid[1];
        Ty *rt;
        if (na < 2 || n->kid[2]->k != N_STR)
            ml_error(n, "as T \"template\" operands...");
        if (head(tn) && strcmp(head(tn), ":") == 0 && tn->n == 3 && tn->kid[2]->k == N_SYM && ml_asm_reg(intern_str(tn->kid[2]->sym)) >= 0)
            tn = tn->kid[1];
        rt = ml_type(tn);
        if (rt->k != K_VOID && !ty_isint(rt) && rt->k != K_PTR)
            ml_error(n->kid[1], "as gives an integer or a pointer, not %s", tyname(rt));
        for (k = 3; k < n->n; k++) {
            Node *a = n->kid[k];
            Ty *t;
            if (a->k == N_STR && a->s[0] == '~') {
                if (ml_asm_reg(a->s + 1) < 0 && strcmp(a->s, "~memory") && strcmp(a->s, "~cc"))
                    ml_error(a, "'%s' is not a register", a->s + 1);
                continue;
            }
            if (head(a) && strcmp(head(a), ":") == 0 && a->n == 3 && a->kid[2]->k == N_SYM && ml_asm_reg(intern_str(a->kid[2]->sym)) >= 0)
                a = a->kid[1];
            t = chk(c, a);
            need_value(a);
            if (!ty_isint(t) && t->k != K_PTR && t->k != K_ARR && !t->slice)
                ml_error(a, "an operand of as is an integer or a pointer (or a slice: its p), not %s", tyname(t));
        }
        return set(n, rt, 0);
    }
    if (strcmp(h, "ar") == 0) {
        /* [a b c]: an array of their type (numbers meet as arithmetic's do; literals alone are i64 or f64) */
        Ty *t;
        int lit;
        if (!na)
            ml_error(n, "an array of nothing");
        t = chk(c, n->kid[1]);
        need_value(n->kid[1]);
        lit = n->kid[1]->lit;
        for (k = 2; k < n->n; k++) {
            Ty *b = chk(c, n->kid[k]);
            need_value(n->kid[k]);
            if (ty_isnum(t) && ty_isnum(b)) {
                t = ty_unify(t, lit, b, n->kid[k]->lit);
                lit = lit && n->kid[k]->lit;
            } else if (node_aty(n->kid[k]) != node_aty(n->kid[1]) &&
                       !((node_aty(n->kid[k])->k == K_ARR || node_aty(n->kid[k])->slice) &&
                         (node_aty(n->kid[1])->k == K_ARR || node_aty(n->kid[1])->slice) &&
                         node_aty(n->kid[k])->b == node_aty(n->kid[1])->b))
                ml_error(n->kid[k], "%s in an array of %s", tyname(node_aty(n->kid[k])), tyname(node_aty(n->kid[1])));
        }
        { /* text, and arrays of other lengths or slices of the same element: an array of slices */
            int sl = 0, ok = 1;
            Ty *e = 0;
            for (k = 1; k < n->n && ok; k++) {
                Ty *a = node_aty(n->kid[k]);
                if (a->k != K_ARR && !a->slice)
                    ok = 0;
                else {
                    ok = !e || a->b == e;
                    e = a->b;
                    sl |= n->kid[k]->k == N_STR || a->slice || a != node_aty(n->kid[1]);
                }
            }
            if (ok && sl) {
                for (k = 1; k < n->n; k++)
                    can_assign(n->kid[k], ty_slice(e), n->kid[k]->ty);
                return set(n, ty_arr(ty_slice(e), na), 0);
            }
        }
        if (lit)
            t = declared_type(n->kid[1]) == t_f64 || t->k == K_FLT ? t_f64 : t_i64;
        if (!ty_isnum(t))
            t = node_aty(n->kid[1]);
        for (k = 1; k < n->n; k++)
            can_assign(n->kid[k], t, n->kid[k]->ty);
        return set(n, ty_arr(t, na), 0);
    }
    if (strcmp(h, "hs") == 0) {
        /* hs x: a hash of x, a u64; of a slice, of what it holds */
        Node *x;
        Ty *t;
        if (na != 1)
            ml_error(n, "hs x");
        x = n->kid[1];
        t = chk(c, x);
        need_value(x);
        if (t->slice) {
            Node *s = node_new(N_INT, n->line, n->col);
            s->i = ty_size(t->b);
            n->kid[0] = node_sym("_hsb", n->line, n->col);
            n->kid[1] = form(n, ":", form(n, ".", x, node_sym("p", n->line, n->col)), form(n, "*", node_sym("u8", n->line, n->col), 0));
            node_add(n, form(n, "*", form(n, ".", x, node_sym("n", n->line, n->col)), s));
        } else if (t->k == K_INT || t->k == K_UINT || t->k == K_FLT || t->k == K_PTR) {
            n->kid[0] = node_sym("_hsi", n->line, n->col);
            n->kid[1] = form(n, ":", x, node_sym("u", n->line, n->col));
        } else
            ml_error(n, "hs of %s", tyname(t));
        return chk(c, n);
    }
    if (strcmp(h, "fm") == 0) {
        /* fm a b c: the text pr would print (no newline), a new []u8 (malloc'd) */
        for (k = 1; k < n->n; k++) {
            Ty *t;
            chk(c, n->kid[k]);
            need_value(n->kid[k]);
            t = node_aty(n->kid[k]);
            if (t->lam)
                ml_error(n->kid[k], "fm of a lambda");
        }
        return set(n, ty_slice(t_u8), 0);
    }
    if (strcmp(h, "pr") == 0) {
        for (k = 1; k < n->n; k++) {
            chk(c, n->kid[k]);
            need_value(n->kid[k]);
        }
        return set(n, t_void, 0);
    }
    if (strcmp(h, "sz") == 0 && na == 1) {
        /* sz(T), or sz(e): the bytes of e's type (e is not evaluated) */
        if (is_type(n->kid[1]) && !(n->kid[1]->k == N_SYM && lookup(c->fn, n->kid[1]->sym))) /* (a variable v: its size) */
            ml_type(n->kid[1]);
        else {
            Ty *t;
            chk(c, n->kid[1]);
            t = node_aty(n->kid[1]);
            if (t->k == K_VOID)
                ml_error(n, "sz of nothing");
        }
        return set(n, t_i64, 1);
    }
    if (strcmp(h, "fn") == 0 && na >= 2 && n->kid[1]->k == N_LIST) {
        /* (fn (params) body): a function of its own, named for the place it was written; it sees its parameters
           and the globals, not the variables around it */
        if (!n->fn) {
            char name[64];
            Node *d = node_list(n->line, n->col);
            Fn *f;
            sprintf(name, "__ml_fn_%lu_%lu", (unsigned long)n->line, (unsigned long)n->col);
            for (k = 1; fn_any(intern_cstr(name)); k++) /* (a lambda in each copy of a generic function) */
                sprintf(name, "__ml_fn_%lu_%lu_%lu", (unsigned long)n->line, (unsigned long)n->col, (unsigned long)k);
            d->file = n->file;
            node_add(d, n->kid[0]);
            node_add(d, node_sym(name, n->line, n->col));
            for (k = 1; k < n->n; k++)
                node_add(d, n->kid[k]);
            f = fn_add(intern_cstr(name), n);
            f->def = d;
            f->lambda = 1;
            f->outer = c->fn;
            declare_params(f, n->kid[1], 0, 0);
            for (k = 0; k < f->nparams && k < 64; k++) /* (its untyped parameters take the types it is called with) */
                if (n->kid[1]->kid[k]->k == N_SYM)
                    f->untyped |= (u64)1 << k;
            n->fn = f;
            n->ty = ty_lam(f);
        }
        return n->ty;
    }
    if (strcmp(h, "fn") == 0 || strcmp(h, "ext") == 0 || strcmp(h, "gpu") == 0)
        ml_error(n, "'%s' belongs at the top level", h);
    if (strcmp(h, "sync") == 0 && na == 0) /* a kernel: the threads of the block wait for each other; the host: for the device */
        return set(n, t_void, 0);
    if (strcmp(h, "go") == 0) {
        /* go k grid block args...: a launch of grid blocks of block threads each */
        Fn *f = na >= 3 && n->kid[1]->k == N_SYM ? fn_find(n->kid[1]->sym) : 0;
        if (!f || !f->kernel)
            ml_error(n, "go kernel grid block args...");
        if (c->fn && c->fn->kernel)
            ml_error(n, "a kernel launches no kernels");
        if (na - 3 != f->nparams)
            ml_error(n, "'%s' takes %lu arguments, not %lu", intern_str(f->name), (unsigned long)f->nparams, (unsigned long)(na - 3));
        for (k = 4; k < n->n; k++)
            chk(c, n->kid[k]);
        if (f->untyped) /* a generic kernel: its copy for these arguments */
            f = instance_args(f, n->kid + 4, n);
        else
            f->used = 1;
        n->kid[1]->fn = f;
        set(n->kid[1], t_void, 0);
        for (k = 2; k < n->n; k++) {
            if (k < 4 && is_dims(c, n->kid[k])) {
                /* (x y) or (x y z): a launch shape of two or three dimensions */
                Node *d = n->kid[k];
                u32 j;
                if (d->n < 2 || d->n > 3)
                    ml_error(d, "a launch shape is a number, (x y) or (x y z)");
                for (j = 0; j < d->n; j++) {
                    chk(c, d->kid[j]);
                    need_int(d->kid[j]);
                }
                d->op = 3; /* (gen: a shape, not a call) */
                set(d, t_void, 0);
                continue;
            }
            if (k < 4) {
                chk(c, n->kid[k]);
                need_int(n->kid[k]);
            } else
                can_assign(n->kid[k], f->pty[k - 4], n->kid[k]->ty);
        }
        return set(n, t_void, 0);
    }
    if (strcmp(h, "xadd") == 0 && na == 2) {
        /* xadd p v: *p += v at once for every thread; the value *p had */
        Ty *t = chk(c, n->kid[1]);
        if (t->k == K_ARR)
            t = ty_ptr(t->b);
        if (t->k != K_PTR || !ty_isnum(t->b) || t->b->sz < 4)
            ml_error(n, "xadd p v: p points to a 32- or 64-bit number, not %s", tyname(t));
        chk(c, n->kid[2]);
        if (t->b->k == K_FLT)
            need_value(n->kid[2]);
        else
            need_int(n->kid[2]);
        return set(n, t->b, 0);
    }
    if (strcmp(h, "sh") == 0 && na == 1 && head(n->kid[1]) && strcmp(head(n->kid[1]), ":") == 0 && n->kid[1]->n == 3 &&
        n->kid[1]->kid[1]->k == N_SYM) {
        /* sh x:T: shared by the threads of a block */
        Node *d = n->kid[1], *x = d->kid[1];
        Ty *t = ml_type(d->kid[2]);
        if (!c->fn || !c->fn->kernel)
            ml_error(n, "shared memory (sh) belongs to a kernel");
        if (!d->var) {
            if (var_find(c->fn, x->sym))
                ml_error(x, "'%s' is defined twice", intern_str(x->sym));
            d->var = var_new(&c->fn->vars, x->sym, t);
            d->var->shared = 1;
            d->var->global = 1;
        }
        x->var = d->var;
        set(x, t, 0);
        set(d, t_void, 0);
        return set(n, t_void, 0);
    }
    if ((strcmp(h, "mk") == 0 || strcmp(h, "gm") == 0) && na == 2 && is_type(n->kid[1])) {
        /* mk T n: a new []T of n, cleared (calloc); gm T n: a *T to n of them the host and the device share */
        Ty *t = ml_type(n->kid[1]);
        if (t->k == K_VOID)
            ml_error(n->kid[1], "%s of v", h);
        chk(c, n->kid[2]);
        need_int(n->kid[2]);
        return set(n, h[0] == 'm' ? ty_slice(t) : ty_ptr(t), 0);
    }
    if (strcmp(h, "gm") == 0 && na == 1) {
        /* gm n: n bytes the host and the device share (cudaMallocManaged) */
        chk(c, n->kid[1]);
        need_int(n->kid[1]);
        return set(n, ty_ptr(t_u8), 0);
    }
    if (strcmp(h, ".") == 0 && na == 2 && n->kid[2]->k == N_SYM) {
        /* r.x, and p.x through a pointer to a record */
        Ty *t = chk(c, n->kid[1]), *ft;
        int fi;
        if (node_aty(n->kid[1])->k == K_ARR && is_sym(n->kid[2], "n")) { /* a.n of an array: its length, a constant */
            u32 len = node_aty(n->kid[1])->n;
            n->k = N_INT;
            n->i = len;
            n->n = 0;
            n->op = 0;
            return chk(c, n);
        }
        if ((node_aty(n->kid[1])->k == K_ARR || t->slice) && !is_sym(n->kid[2], "n") && !is_sym(n->kid[2], "p"))
            ml_error(n->kid[2], "'.%s' of %s: its length is .n%s", intern_str(n->kid[2]->sym), tyname(node_aty(n->kid[1])),
                     t->slice ? ", its address .p" : "");
        if (t->k == K_PTR && t->b->k == K_REC)
            t = t->b;
        if (t->k != K_REC)
            ml_error(n, "'.%s' of %s, which is not a record", intern_str(n->kid[2]->sym), tyname(t));
        fi = ty_field(t, n->kid[2]->sym);
        if (fi < 0)
            ml_error(n->kid[2], "%s has no field '%s'", tyname(t), intern_str(n->kid[2]->sym));
        n->i = (u64)fi;
        ft = t->fty[fi];
        if (ft->k == K_ARR) { /* an array field is used as the address of its first element */
            set(n, ty_ptr(ft->b), 0);
            n->op = 1; /* (not assignable) */
            return n->ty;
        }
        return set(n, ft, 0);
    }
    if (strcmp(h, "..") == 0)
        ml_error(n, "a range belongs in a loop: @ i a..b");
    if (strcmp(h, "gd") == 0 && na == 1 && n->kid[1]->k == N_SYM) {
        /* gd d (a script's): d, when its first d[k] = v or push &d x makes it, is a global */
        if (ngd < 256) {
            gd_name[ngd] = n->kid[1]->sym;
            gd_file[ngd++] = n->file;
        }
        n->n = 1;
        n->kid[0] = node_sym("do", n->line, n->col);
        return set(n, t_void, 0);
    }
    if (strcmp(h, "gl") == 0 && na == 2) {
        /* gl name expr (a script's): name is a global, of expr's type, given expr here */
        Ty *t = 0;
        u32 name;
        Var *v;
        chk(c, n->kid[2]);
        name = decl_name(n->kid[1], &t, 0);
        v = glob_in(name, n->file);
        if (!v) {
            v = var_new(&globals, name, t ? t : declared_type(n->kid[2]));
            v->global = 1;
            v->file = n->file;
        }
        can_assign(n->kid[2], v->ty, n->kid[2]->ty);
        n->kid[0] = node_sym("=", n->kid[0]->line, n->kid[0]->col); /* (from now on an assignment of it) */
        n->kid[1] = node_sym(intern_str(name), n->kid[1]->line, n->kid[1]->col);
        n->kid[1]->var = v;
        set(n->kid[1], v->ty, 0);
        return set(n, v->ty, 0);
    }
    /* ---- assignment and declarations ---- */
    if (strcmp(h, "=") == 0 && na == 2) {
        Node *l = n->kid[1], *r = n->kid[2];
        if (l->k == N_LIST && l->n >= 1 && (is_sym(l->kid[0], "ar") || (l->kid[0]->k == N_SYM && !l->kid[0]->op &&
                                             (isalpha((u8)intern_str(l->kid[0]->sym)[0]) || intern_str(l->kid[0]->sym)[0] == '_') &&
                                             !fn_find(l->kid[0]->sym) && !rec_find(l->kid[0]->sym) && !is_keyword(l->kid[0]->sym))))
            return destructure(c, n);
        map_decl(c, l, r);
        if (l->k == N_SYM && !lookup(c->fn, l->sym)) {
            if (is_keyword(l->sym))
                ml_error(l, "'%s' is a keyword", intern_str(l->sym));
            chk(c, r);
            l->var = var_new(&c->fn->vars, l->sym, declared_type(r));
            set(l, l->var->ty, 0);
            return set(n, l->var->ty, 0);
        }
        if (head(l) && strcmp(head(l), ":") == 0 && l->kid[1]->k == N_SYM && (l->var || !var_find(c->fn, l->kid[1]->sym))) {
            Ty *t = ml_type(l->kid[2]);
            if (l->var) { /* (checked again) */
                chk(c, r);
                return set(n, t, 0);
            }
            if (t->k == K_VOID || t->k == K_ARR)
                ml_error(l, "a variable of %s cannot be given a value", tyname(t));
            l->kid[1]->var = l->var = var_new(&c->fn->vars, l->kid[1]->sym, t);
            set(l->kid[1], t, 0);
            set(l, t, 0);
            chk(c, r);
            can_assign(r, t, r->ty);
            return set(n, t, 0);
        }
        chk(c, l);
        if (l->k == N_SYM && l->var && l->var->ty->k == K_ARR) { /* a = b: the array copied */
            chk(c, r);
            can_assign(r, l->var->ty, r->ty);
            return set(n, t_void, 0);
        }
        if (!is_lvalue(l))
            ml_error(l, "this cannot be assigned");
        chk(c, r);
        can_assign(r, l->ty, r->ty);
        return set(n, l->ty, 0);
    }
    if (na == 2 && strlen(h) >= 2 && h[strlen(h) - 1] == '=' && strcmp(h, "==") && strcmp(h, "!=") && strcmp(h, "<=") &&
        strcmp(h, ">=")) {
        Node *l = n->kid[1], *r = n->kid[2];
        map_decl(c, l, r);
        chk(c, l);
        if (l->k != N_STR && node_aty(l)->k == K_ARR && strchr("+-*/%&|^<>", h[0])) /* a op= e of an array: of each element */
            return elementwise(c, n, h, 1);
        if (!is_lvalue(l))
            ml_error(l, "this cannot be assigned");
        if (strcmp(h, "+=") == 0 && l->ty == ty_slice(t_u8) && (r->k == N_STR || chk(c, r) == ty_slice(t_u8))) {
            /* s += t of text: s = s + t */
            n->kid[0] = node_sym("=", n->line, n->col);
            n->kid[2] = form(n, "_cat", node_copy(l), r);
            return chk(c, n);
        }
        if (num_rec(l->ty) && strchr("+-*/%", h[0]) && h[1] == '=') { /* r op= e of a record: r = r op e */
            char op[2];
            op[0] = h[0];
            op[1] = 0;
            n->kid[0] = node_sym("=", n->line, n->col);
            n->kid[2] = form(n, op, node_copy(l), r);
            return chk(c, n);
        }
        if (l->ty->slice) /* (r not checked first: it is fused into the loop) */
            return elementwise(c, n, h, 1);
        chk(c, r);
        need_value(r);
        if (l->ty->k == K_PTR && (h[0] == '+' || h[0] == '-') && ty_isint(r->ty))
            return set(n, l->ty, 0);
        if (!ty_isnum(l->ty) || !ty_isnum(r->ty))
            ml_error(n, "'%s' needs numbers", h);
        if ((strchr("%&|^<>", h[0])) && (!ty_isint(l->ty) || !ty_isint(r->ty)))
            ml_error(n, "'%s' needs integers", h);
        return set(n, l->ty, 0);
    }
    if (strcmp(h, ":") == 0 && na == 2) {
        Ty *t = ml_type(n->kid[2]);
        Node *e = n->kid[1];
        if (n->var)
            return set(n, t_void, 0); /* (checked again) */
        if (e->k == N_SYM && !var_find(c->fn, e->sym)) { /* x:T declares x */
            if (is_keyword(e->sym))
                ml_error(e, "'%s' is a keyword", intern_str(e->sym));
            if (t->k == K_VOID)
                ml_error(n, "a variable of v");
            e->var = n->var = var_new(&c->fn->vars, e->sym, t);
            set(e, t, 0);
            return set(n, t_void, 0);
        }
        chk(c, e);
        need_value(e);
        if (t->k == K_ARR || (t->k == K_FLT && e->ty->k == K_PTR) || (t->k == K_PTR && e->ty->k == K_FLT))
            ml_error(n, "%s cannot be made %s", tyname(e->ty), tyname(t));
        return set(n, t, 0);
    }
    /* ---- operators ---- */
    if (na == 1 && (strcmp(h, "-") == 0 || strcmp(h, "~") == 0)) {
        chk(c, n->kid[1]);
        if (h[0] == '-' && ew_of(c, n))
            return elementwise(c, n, h, 0);
        if (h[0] == '~')
            need_int(n->kid[1]);
        else if (!ty_isnum(n->kid[1]->ty))
            ml_error(n, "'-' needs a number");
        return set(n, n->kid[1]->ty, n->kid[1]->lit);
    }
    if (na == 1 && strcmp(h, "!") == 0) {
        chk(c, n->kid[1]);
        need_value(n->kid[1]);
        return set(n, t_i32, 0);
    }
    if (na == 1 && strcmp(h, "*") == 0) {
        Ty *t = chk(c, n->kid[1]);
        if (t->k != K_PTR || t->b->k == K_VOID)
            ml_error(n, "'*' of %s", tyname(t));
        return set(n, t->b->k == K_ARR ? ty_ptr(t->b->b) : t->b, 0);
    }
    if (na == 1 && strcmp(h, "&") == 0) {
        Node *e = n->kid[1];
        if (e->k == N_SYM && !var_find(c->fn, e->sym) && fn_find(e->sym)) { /* &f: f's address, also of f() */
            e->fn = fn_find(e->sym);
            set(e, fn_type(e->fn), 0);
            return set(n, e->ty, 0);
        }
        chk(c, e);
        if (e->k == N_SYM && e->var && e->var->ty->k == K_ARR)
            return set(n, e->ty, 0);
        if (!is_lvalue(e))
            ml_error(n, "'&' of something that is not a variable or a place in memory");
        return set(n, ty_ptr(e->ty), 0);
    }
    if (strcmp(h, "[]") == 0 && (na == 1 || (na == 2 && head(n->kid[2]) && strcmp(head(n->kid[2]), "..") == 0 && n->kid[2]->n >= 2))) {
        /* a[lo..hi], a[]: a slice of an array, a pointer or a slice */
        Ty *t;
        chk(c, n->kid[1]);
        t = node_aty(n->kid[1]);
        if (!(t->k == K_ARR || t->slice || (na == 2 && t->k == K_PTR && t->b->k != K_VOID)))
            ml_error(n, "a slice of %s%s", tyname(t), t->k == K_PTR ? ": a pointer needs its bounds, p[lo..hi]" : "");
        if (na == 2) {
            Node *r = n->kid[2];
            if (r->n == 2 && t->k == K_PTR)
                ml_error(n, "a pointer needs its bounds: p[lo..hi]");
            chk(c, r->kid[1]);
            need_int(r->kid[1]);
            if (r->n == 3) {
                chk(c, r->kid[2]);
                need_int(r->kid[2]);
            }
            set(r, t_i64, 0);
        }
        return set(n, ty_slice(t->b), 0);
    }
    if (strcmp(h, "[]") == 0 && na == 2 && ew_ix(n) && ew_of(c, n)) /* s[I]: a new slice of s[I[i]] */
        return elementwise(c, n, h, 0);
    if (strcmp(h, "[]") == 0 && na == 2) {
        Ty *t = chk(c, n->kid[1]);
        if (t->map) { /* d[k]: *_mat(&d k), k's place in d, made if not there */
            Node *d = n->kid[1], *key = n->kid[2];
            if (!is_lvalue(d))
                ml_error(d, "a map indexed must be a variable or a place in memory");
            if (key->k == N_STR && t->b->fty[1]->slice)
                key = str_slice(key);
            else {
                Ty *kt = t->b->fty[1], *g = chk(c, key);
                if ((kt->slice || num_rec(kt) || kt->k == K_REC) != (g->slice || g->k == K_REC || node_aty(key)->k == K_ARR) ||
                    ((kt->slice || kt->k == K_REC) && g != kt && !(kt->slice && node_aty(key)->k == K_ARR && node_aty(key)->b == kt->b)))
                    ml_error(key, "a key of %s is %s, not %s", tyname(t), tyname(kt), key->k == N_STR ? "text" : tyname(node_aty(key)));
            }
            n->kid[0] = node_sym("*", n->line, n->col);
            n->kid[1] = form(n, "_mat", form(n, "&", d, 0), key);
            n->n = 2;
            return chk(c, n);
        }
        if (t->slice || t->k == K_ARR)
            t = ty_ptr(t->b);
        chk(c, n->kid[2]);
        need_int(n->kid[2]);
        if (t->k != K_PTR || t->b->k == K_VOID)
            ml_error(n, "indexing %s", tyname(t));
        return set(n, t->b->k == K_ARR ? ty_ptr(t->b->b) : t->b, 0);
    }
    if (na == 2 && strcmp(h, "**") == 0) {
        /* a**k, k a whole number 1..8: a*a*... (a once); else pow(a b), an f64 */
        Node *a = n->kid[1], *b = n->kid[2];
        if (ew_of(c, n))
            return elementwise(c, n, h, 0);
        chk(c, a);
        chk(c, b);
        need_value(a);
        need_value(b);
        if (!ty_isnum(a->ty) || !ty_isnum(b->ty))
            ml_error(n, "'**' of %s and %s", tyname(a->ty), tyname(b->ty));
        if (b->k == N_INT && b->i >= 1 && b->i <= 8) {
            Node *x = a, *m, *d = form(n, "do", 0, 0);
            u32 j;
            if (a->k != N_SYM) {
                x = ew_sym(n, "_p%u", ew_count++);
                node_add(d, form(n, "=", x, a));
            }
            m = node_copy(x);
            for (j = 1; j < b->i; j++)
                m = form(n, "*", m, node_copy(x));
            node_add(d, m);
            *n = *d;
            return chk(c, n);
        }
        n->kid[0] = node_sym("pow", n->line, n->col);
        n->kid[1] = form(n, ":", a, node_sym("f", n->line, n->col));
        n->kid[2] = form(n, ":", b, node_sym("f", n->line, n->col));
        return chk(c, n);
    }
    if (na >= 2 && (strcmp(h, "+") == 0 || strcmp(h, "-") == 0 || strcmp(h, "*") == 0 || strcmp(h, "/") == 0 ||
                    strcmp(h, "%") == 0 || strcmp(h, "&") == 0 || strcmp(h, "|") == 0 || strcmp(h, "^") == 0 ||
                    strcmp(h, "<<") == 0 || strcmp(h, ">>") == 0)) {
        Ty *t;
        int lit;
        if (na > 2 && (strcmp(h, "-") == 0 || strcmp(h, "/") == 0 || strcmp(h, "%") == 0 || h[0] == '<' || h[0] == '>'))
            ml_error(n, "'%s' takes two operands", h);
        if (h[0] == '+' && is_text(c, n)) { /* a + b + ... of text: joined, (_cat (_cat a b) ...) */
            while (n->n > 3) {
                n->kid[1] = form(n, "_cat", n->kid[1], n->kid[2]);
                for (k = 2; k + 1 < n->n; k++)
                    n->kid[k] = n->kid[k + 1];
                n->n--;
            }
            n->kid[0] = node_sym("_cat", n->line, n->col);
            return chk(c, n);
        }
        if (ew_of(c, n)) /* element by element */
            return elementwise(c, n, h, 0);
        for (k = 1; k < n->n; k++)
            if (n->kid[k]->k == N_STR) /* ("abc" - 1: its address, which is not what text is for) */
                ml_error(n, "'%s' of text and a number (a piece of it is s[a..b]; text joins with + of text)", h);
        if (n->n == 3 && strchr("+-*/%", h[0]) && !h[1] && (num_rec(chk(c, n->kid[1])) || num_rec(chk(c, n->kid[2]))))
            return rec_arith(c, n, h);
        chk(c, n->kid[1]);
        need_value(n->kid[1]);
        t = n->kid[1]->ty;
        lit = n->kid[1]->lit;
        for (k = 2; k < n->n; k++) {
            Node *b = n->kid[k];
            chk(c, b);
            need_value(b);
            if ((h[0] == '+' || h[0] == '-') && (t->k == K_PTR || t->k == K_ARR) && ty_isint(b->ty)) {
                t = t->k == K_ARR ? ty_ptr(t->b) : t;
                lit = 0;
                continue;
            }
            if (h[0] == '+' && (b->ty->k == K_PTR || b->ty->k == K_ARR) && ty_isint(t)) {
                t = b->ty->k == K_ARR ? ty_ptr(b->ty->b) : b->ty;
                lit = 0;
                continue;
            }
            if (h[0] == '-' && (t->k == K_PTR || t->k == K_ARR) && (b->ty->k == K_PTR || b->ty->k == K_ARR)) {
                t = t_i64;
                lit = 0;
                continue;
            }
            if (!ty_isnum(t) || !ty_isnum(b->ty))
                ml_error(n, "'%s' of %s and %s", h, tyname(t), tyname(b->ty));
            if (strchr("%&|^<>", h[0]) && (!ty_isint(t) || !ty_isint(b->ty)))
                ml_error(n, "'%s' needs integers", h);
            if (h[0] == '<' || h[0] == '>') /* a shift has its left operand's type */
                lit = lit && b->lit;
            else {
                t = ty_unify(t, lit, b->ty, b->lit);
                lit = lit && b->lit;
            }
        }
        return set(n, t, lit);
    }
    if (na == 2 && (strcmp(h, "==") == 0 || strcmp(h, "!=") == 0 || strcmp(h, "<") == 0 || strcmp(h, "<=") == 0 ||
                    strcmp(h, ">") == 0 || strcmp(h, ">=") == 0)) {
        Ty *a = chk(c, n->kid[1]), *b = chk(c, n->kid[2]);
        need_value(n->kid[1]);
        need_value(n->kid[2]);
        if (node_aty(n->kid[1])->k == K_ARR || node_aty(n->kid[2])->k == K_ARR)
            a = b = ty_slice(t_u8); /* (arrays: by what they hold, as slices) */
        if ((a->slice || b->slice) && (h[0] == '<' || h[0] == '>')) { /* in order of what they hold: (< (_cmp a b) 0) */
            if (n->kid[1]->k == N_STR)
                n->kid[1] = str_slice(n->kid[1]);
            if (n->kid[2]->k == N_STR)
                n->kid[2] = str_slice(n->kid[2]);
            n->kid[1] = form(n, "_cmp", n->kid[1], n->kid[2]);
            n->kid[2] = node_new(N_INT, n->line, n->col);
            return chk(c, n);
        }
        if ((a->slice || b->slice) && (h[0] == '=' || h[0] == '!')) { /* slices are equal when what they hold is */
            if (n->kid[1]->k == N_STR)
                n->kid[1] = str_slice(n->kid[1]);
            if (n->kid[2]->k == N_STR)
                n->kid[2] = str_slice(n->kid[2]);
            if (h[0] == '=')
                n->kid[0] = node_sym("_eqs", n->line, n->col);
            else {
                n->kid[1] = form(n, "_eqs", n->kid[1], n->kid[2]);
                n->kid[0] = node_sym("!", n->line, n->col);
                n->n = 2;
            }
            return chk(c, n);
        }
        if (ty_unify(a, n->kid[1]->lit, b, n->kid[2]->lit)->k == K_VOID || a->k == K_REC || b->k == K_REC)
            ml_error(n, "%s and %s cannot be compared", tyname(a), tyname(b));
        return set(n, t_i32, 0);
    }
    if (na >= 2 && (strcmp(h, "&&") == 0 || strcmp(h, "||") == 0)) {
        for (k = 1; k < n->n; k++) {
            chk(c, n->kid[k]);
            need_value(n->kid[k]);
        }
        return set(n, t_i32, 0);
    }
    if (n->kid[0]->op || strchr("+-*/%&|^<>=!~.:", h[0]))
        ml_error(n, "'%s' does not take %lu operand%s", h, (unsigned long)na, na == 1 ? "" : "s");
    {
        Var *v = var_find(c->fn, n->kid[0]->sym);
        Ty *r = rec_find(n->kid[0]->sym);
        if (v && !fn_find(n->kid[0]->sym)) /* (a variable that cannot be called does not hide a function: ks = ks(d)) */
            ml_error(n, "'%s' is a variable, not a function", h);
        if (r) { /* P(a b): a record, its fields in order, the rest zero */
            if (na > r->nf)
                ml_error(n, "%s has %lu field%s", h, (unsigned long)r->nf, r->nf == 1 ? "" : "s");
            for (k = 1; k < n->n; k++) {
                chk(c, n->kid[k]);
                can_assign(n->kid[k], r->fty[k - 1], n->kid[k]->ty);
            }
            return set(n, r, 0);
        }
    }
    if (strcmp(h, "push") == 0 && na == 2 && head(n->kid[1]) && strcmp(head(n->kid[1]), "&") == 0 && n->kid[1]->n == 2 &&
        n->kid[1]->kid[1]->k == N_SYM && !lookup(c->fn, n->kid[1]->kid[1]->sym) && !fn_here(n->kid[1]->kid[1]->sym) &&
        !is_keyword(n->kid[1]->kid[1]->sym)) { /* push &s x, s a new name: s is made a []T, T x's type, empty */
        Node *x = n->kid[2];
        chk(c, x);
        need_value(x);
        made_var(c, n->kid[1]->kid[1]->sym,
                 ty_slice(node_aty(x)->k == K_ARR ? ty_slice(node_aty(x)->b) : x->lit ? declared_type(x) : x->ty));
    }
    if (strcmp(h, "push") == 0 && na == 2 && head(n->kid[1]) && strcmp(head(n->kid[1]), "&") == 0 && n->kid[1]->n == 2 &&
        head(n->kid[1]->kid[1]) && strcmp(head(n->kid[1]->kid[1]), "[]") == 0 && n->kid[1]->kid[1]->n == 3) {
        /* push &d[k] x, d a new name: d is made a map of k's type to []T, T x's type */
        Node *l = n->kid[1]->kid[1], *d = l->kid[1], *key = l->kid[2], *x = n->kid[2];
        if (d->k == N_SYM && !lookup(c->fn, d->sym) && !fn_here(d->sym) && !is_keyword(d->sym) &&
            !(head(key) && strcmp(head(key), "..") == 0)) {
            Ty *kt, *xt;
            chk(c, key);
            chk(c, x);
            need_value(key);
            need_value(x);
            kt = node_aty(key)->k == K_ARR ? ty_slice(node_aty(key)->b) : key->lit ? declared_type(key) : key->ty;
            xt = node_aty(x)->k == K_ARR ? ty_slice(node_aty(x)->b) : x->lit ? declared_type(x) : x->ty;
            made_var(c, d->sym, ty_map(kt, ty_slice(xt)));
        }
    }
    if (strcmp(h, "in") == 0 && na == 2 && !fn_find(n->kid[0]->sym) && !lookup(c->fn, n->kid[0]->sym)) {
        /* in x s: x a key of the map s, an element of the slice or array s, or a piece of the text s (0 or 1) */
        Node *x = n->kid[1], *s = n->kid[2];
        Ty *st = chk(c, s), *xt = x->k == N_STR ? ty_slice(t_u8) : chk(c, x);
        if (st->map)
            *n = *form(n, "has", s, x);
        else if ((st == ty_slice(t_u8) || s->k == N_STR) && xt == ty_slice(t_u8))
            *n = *form(n, ">=", form(n, "fs", s, x), node_new(N_INT, n->line, n->col));
        else if (st->slice || node_aty(s)->k == K_ARR)
            *n = *form(n, ">=", form(n, "find", node_aty(s)->k == K_ARR ? form(s, "[]", s, 0) : s, x),
                       node_new(N_INT, n->line, n->col));
        else
            ml_error(n, "in x s: s is a map, a slice or an array, not %s", tyname(st));
        return chk(c, n);
    }
    if (strcmp(h, "sum") == 0 && na == 1 && fn_find(n->kid[0]->sym) && fn_find(n->kid[0]->sym)->file > 1 &&
        !lookup(c->fn, n->kid[0]->sym) && ew_form(c, n->kid[1]) && ew_of(c, n->kid[1])) { /* sum(a*b): no slice made */
        Ty *t = ew_sum(c, n);
        if (t)
            return t;
    }
    if (ew_fn(c, n) && ew_of(c, n)) /* f of each element */
        return elementwise(c, n, h, 0);
    return chk_call(c, n);
}


/* a new variable made by d[k] = v or push &d x: main's, or a global when gd said so */
static Var *made_var(Cx *c, u32 sym, Ty *t)
{
    Fn *f = outermost(c->fn);
    Var *v;
    u32 k;
    for (k = 0; k < ngd; k++)
        if (gd_name[k] == sym && gd_file[k] == f->def->file) {
            v = var_new(&globals, sym, t);
            v->global = 1;
            v->file = f->def->file;
            return v;
        }
    v = var_new(&f->vars, sym, t);
    v->zero = 1;
    return v;
}

/* the function a lambda was written in (the one it was, of a copy), and so on out: where a name made in it lives */
static Fn *outermost(Fn *f)
{
    while (f->lambda && (f->outer || (f->of && f->of->outer)))
        f = f->outer ? f->outer : f->of->outer;
    return f;
}

/* d[k] = v, d[k] += v ..., d a new name: d is made a map, [K]V of k's type and v's (a string's: a []u8), empty */
static void map_decl(Cx *c, Node *l, Node *r)
{
    Node *d, *k;
    Ty *kt, *vt;
    if (!(head(l) && strcmp(head(l), "[]") == 0 && l->n == 3) || l->kid[1]->k != N_SYM)
        return;
    d = l->kid[1];
    k = l->kid[2];
    if (lookup(c->fn, d->sym) || fn_here(d->sym) || rec_find(d->sym) || is_keyword(d->sym) || (head(k) && strcmp(head(k), "..") == 0))
        return;
    chk(c, k);
    chk(c, r);
    need_value(k);
    need_value(r);
    kt = node_aty(k)->k == K_ARR ? ty_slice(node_aty(k)->b) : k->lit ? declared_type(k) : k->ty;
    vt = node_aty(r)->k == K_ARR ? ty_slice(node_aty(r)->b) : r->lit ? declared_type(r) : r->ty;
    if (kt->k == K_REC && !kt->slice)
        ml_error(k, "a map's key is a number, a pointer or a slice, not %s", tyname(kt));
    made_var(c, d->sym, ty_map(kt, vt));
}

/* ---- element-wise arithmetic of slices ----
   An expression of + - * / % & | ^ << >> (and unary -) with a slice among its operands is a new slice of the
   expression for each i, its slices indexed and its numbers evaluated once, the expressions of slices within it
   fused into the one loop:
     a*b + 1:  (do (= _sK a) (= _sK' b) (= _nK len) (= _rK (mk T _nK)) (@ _iK (.. 0 _nK) (= ([] _rK _iK) (+ (* ([] _sK _iK) ([] _sK' _iK)) 1))) _rK)
   (len the shortest's); s op= e, s a slice, does it in place, (op= ([] _sK _iK) e_i), its value s. */

static int ew_op(const char *h)
{
    static const char *ops[] = {"+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", "**", 0};
    int k;
    for (k = 0; h && ops[k]; k++)
        if (strcmp(h, ops[k]) == 0)
            return 1;
    return 0;
}

/* f(args) where f takes numbers (every parameter typed, a fixed number of them) */
static Fn *ew_fn(Cx *c, Node *e)
{
    Fn *f;
    if (e->k != N_LIST || e->n < 2 || e->kid[0]->k != N_SYM || e->kid[0]->op || lookup(c->fn, e->kid[0]->sym))
        return 0;
    f = fn_find(e->kid[0]->sym);
    return f && !f->kernel && !f->variadic && !f->untyped && f->nparams == e->n - 1 ? f : 0;
}

/* s[I]: I a slice of indices (an operation of slices); s not a map */
static int ew_ix(Node *e)
{
    return head(e) && strcmp(head(e), "[]") == 0 && e->n == 3 && !(head(e->kid[2]) && strcmp(head(e->kid[2]), "..") == 0);
}

static int ew_form(Cx *c, Node *e)
{
    return (ew_op(head(e)) && e->n >= 2) || ew_fn(c, e) || ew_ix(e);
}

/* whether an argument of A, to a parameter of P, is mapped: a slice of what P takes */
static int ew_map(Ty *P, Ty *A)
{
    Ty *E = A->b;
    return A->slice && A != P && ((ty_isnum(P) && ty_isnum(E)) || P == E || (P->k == K_PTR && E->k == K_PTR));
}

/* the slice type of what a holds: a slice's, an array's (or 0) */
static Ty *ew_sty(Cx *c, Node *a)
{
    Ty *t = chk(c, a);
    return t->slice ? t : node_aty(a)->k == K_ARR ? ty_slice(node_aty(a)->b) : 0;
}

/* an array where a slice is mapped: a[] */
static Node *ew_whole(Node *a)
{
    return a->ty && !a->ty->slice && node_aty(a)->k == K_ARR ? form(a, "[]", a, 0) : a;
}

static int ew_arg(Cx *c, Ty *P, Node *a)
{
    if (ew_form(c, a) && ew_of(c, a))
        return !P->slice;
    return ew_sty(c, a) && ew_map(P, ew_sty(c, a));
}

/* whether e is an operation, or a call of a function of numbers, on slices (when checked) */
static int ew_of(Cx *c, Node *e)
{
    Fn *f;
    u32 k;
    if (ew_op(head(e)) && e->n >= 2) {
        if (strcmp(head(e), "+") == 0 && e->n >= 3 && is_text(c, e)) /* (text joined) */
            return 0;
        for (k = 1; k < e->n; k++) /* (an operation within is looked into, not checked: checked, it would be made a slice) */
            if ((ew_form(c, e->kid[k]) && ew_of(c, e->kid[k])) || chk(c, e->kid[k])->slice || /* (not element-wise: checked as it is) */
                (e->kid[k]->k != N_STR && node_aty(e->kid[k])->k == K_ARR && !(e->n == 2 && strcmp(head(e), "&") == 0)))
                /* (an array: all of it, as a slice; not &a, its address) */
                return 1;
        return 0;
    }
    if (ew_ix(e)) {
        Node *i = e->kid[2];
        if (chk(c, e->kid[1])->map || node_aty(e->kid[1])->map)
            return 0;
        return (ew_form(c, i) && ew_of(c, i)) || (ew_sty(c, i) && ty_isint(ew_sty(c, i)->b));
    }
    if ((f = ew_fn(c, e)) != 0)
        for (k = 1; k < e->n; k++)
            if (ew_arg(c, f->pty[k - 1], e->kid[k]))
                return 1;
    return 0;
}

/* e evaluated once, before the loop: _sK */
static Node *ew_bind(Cx *c, Node *e, Node *d)
{
    Node *s = ew_sym(e, "_s%u", ew_count++);
    chk(c, e);
    need_value(e);
    node_add(d, form(e, "=", s, e));
    return ew_sym(e, "_s%u", ew_count - 1);
}

/* a number, or a slice of them (of slices of them ...): rows of a matrix are slices */
static int ew_num(Ty *t)
{
    return ty_isnum(t) || num_rec(t) || (t->slice && ew_num(t->b));
}

/* the type of a op b's elements: a slice's are its rows' made again (a shift: a's numbers) */
static Ty *ew_unify(Ty *a, int la, Ty *b, int lb, int shift)
{
    if (a->slice || b->slice)
        return ty_slice(ew_unify(a->slice ? a->b : a, a->slice ? 0 : la, b->slice ? b->b : b, b->slice ? 0 : lb, shift));
    if (num_rec(a) || num_rec(b)) /* (records of numbers: field by field) */
        return num_rec(a) ? a : b;
    return shift ? a : ty_unify(a, la, b, lb);
}

/* e for element i (_iK): its leaves bound in d, the length in _nK (*len set once there is one); *t its type */
static Node *ew_elem(Cx *c, Node *e, Node *d, u32 k, Node **len, Ty **t, int *lit)
{
    Node *s, *r;
    Ty *te;
    Fn *f;
    if (ew_ix(e) && ew_of(c, e)) { /* s[I]: s[I[i]], s evaluated once (an array: all of it, a[]) */
        Node *b = e->kid[1];
        Ty *tj, *tb = chk(c, b);
        int lj;
        if (node_aty(b)->k == K_ARR)
            b = form(b, "[]", b, 0);
        b = ew_bind(c, b, d);
        r = form(e, "[]", b, ew_elem(c, ew_whole(e->kid[2]), d, k, len, &tj, &lj));
        *t = tb->b; /* (of a slice, a pointer, an array as a pointer) */
        *lit = 0;
        return r;
    }
    if (ew_of(c, e) && !(ew_op(head(e)) && e->n >= 2)) { /* f(..): f of each, its other arguments evaluated once */
        u32 j;
        Ty *tj;
        int lj;
        f = ew_fn(c, e);
        r = node_list(e->line, e->col);
        node_add(r, node_sym(intern_str(f->name), e->line, e->col));
        for (j = 1; j < e->n; j++)
            node_add(r, ew_arg(c, f->pty[j - 1], e->kid[j]) ? ew_elem(c, ew_whole(e->kid[j]), d, k, len, &tj, &lj) : ew_bind(c, e->kid[j], d));
        *t = fn_ret(f);
        *lit = 0;
        if (*t == t_void)
            ml_error(e, "'%s' gives nothing to make a slice of", intern_str(f->name));
        return r;
    }
    if (ew_of(c, e)) {
        const char *h = head(e);
        u32 j;
        r = node_list(e->line, e->col);
        node_add(r, node_sym(h, e->line, e->col));
        for (j = 1; j < e->n; j++) {
            Ty *tj;
            int lj;
            node_add(r, ew_elem(c, e->kid[j], d, k, len, &tj, &lj));
            if (!ew_num(tj))
                ml_error(e, "'%s' of %s", h, tyname(tj));
            if (j == 1)
                *t = tj, *lit = lj;
            else if (strcmp(h, "**") == 0) /* (a whole power: a's type; else a f64) */
                *t = e->kid[2]->k == N_INT ? *t : t_f64, *lit = 0;
            else {
                *t = ew_unify(*t, *lit, tj, lj, h[0] == '<' || h[0] == '>');
                *lit = *lit && lj;
            }
        }
        return r;
    }
    if (e->k != N_STR) {
        if (!e->ty)
            chk(c, e);
        e = ew_whole(e); /* (an array: all of it) */
    }
    s = ew_bind(c, e, d);
    te = e->ty;
    if (!te->slice) {
        if (!ty_isnum(te) && !num_rec(te))
            ml_error(e, "element by element with %s", tyname(te));
        *t = te;
        *lit = e->lit;
        return s;
    }
    *t = te->b;
    *lit = 0;
    r = form(e, ".", s, ew_sym(e, "n", 0));
    if (*len) { /* _nK: the shortest's length so far */
        Node *q = form(e, "?", form(e, "<", r, ew_sym(e, "_n%u", k)), form(e, ".", node_copy(s), ew_sym(e, "n", 0)));
        node_add(q, ew_sym(e, "_n%u", k));
        r = q;
    }
    node_add(d, form(e, "=", ew_sym(e, "_n%u", k), r));
    *len = d;
    return form(e, "[]", node_copy(s), ew_sym(e, "_i%u", k));
}

/* t written as a type, at's place */
static Node *ty_node(Node *at, Ty *t)
{
    if (t->slice)
        return form(at, "[]", ty_node(at, t->b), 0);
    if (t->map)
        return form(at, "[]", ty_node(at, t->b->fty[1]), ty_node(at, t->b->fty[2]));
    if (t->k == K_PTR)
        return form(at, "*", ty_node(at, t->b), 0);
    if (t->k == K_ARR) {
        Node *n = node_new(N_INT, at->line, at->col);
        n->i = t->n;
        return form(at, "[]", n, ty_node(at, t->b));
    }
    if (t->k == K_FN) {
        Node *p = node_list(at->line, at->col);
        u32 k;
        for (k = 0; k < t->nf; k++)
            node_add(p, ty_node(at, t->fty[k]));
        return form(at, "fn", p, ty_node(at, t->b));
    }
    if (t->lam)
        ml_error(at, "a slice of lambdas");
    return node_sym(tyname(t), at->line, at->col);
}

static Ty *elementwise(Cx *c, Node *n, const char *h, int inplace)
{
    Node *d = form(n, "do", 0, 0), *len = 0, *x, *body;
    Ty *t;
    int lit;
    u32 k = ew_count++;
    if (inplace) {
        Node *l = ew_elem(c, n->kid[1], d, k, &len, &t, &lit), *r = ew_elem(c, n->kid[2], d, k, &len, &t, &lit);
        body = form(n, h, l, r);
        x = ew_sym(n, "_s%u", k + 1); /* (s's) */
    } else {
        body = form(n, "=", form(n, "[]", ew_sym(n, "_r%u", k), ew_sym(n, "_i%u", k)), ew_elem(c, n, d, k, &len, &t, &lit));
        x = ew_sym(n, "_r%u", k);
    }
    if (!inplace) {
        Node *mk = form(n, "mk", ty_node(n, t), ew_sym(n, "_n%u", k));
        mk->i = 1; /* (not cleared: every element is written) */
        node_add(d, form(n, "=", ew_sym(n, "_r%u", k), mk));
    }
    node_add(d, form(n, "@", ew_sym(n, "_i%u", k), form(n, "..", node_new(N_INT, n->line, n->col), ew_sym(n, "_n%u", k))));
    node_add(d->kid[d->n - 1], body);
    node_add(d, x);
    *n = *d;
    return chk(c, n);
}

/* a record of numbers (not a slice, a map or a lambda's) */
static Ty *num_rec(Ty *t)
{
    u32 k;
    if (t->k != K_REC || t->slice || t->map || t->lam || !t->nf)
        return 0;
    for (k = 0; k < t->nf; k++)
        if (!ty_isnum(t->fty[k]))
            return 0;
    return t;
}

/* a op b, a or b a record of numbers: field by field, a number for each field of the other,
   (do (= _aK a) (= _bK b) (R (op _aK.f1 _bK.f1) ...)) */
static Ty *rec_arith(Cx *c, Node *n, const char *h)
{
    Node *a = n->kid[1], *b = n->kid[2], *d = form(n, "do", 0, 0), *r;
    Ty *t = num_rec(a->ty) ? a->ty : b->ty;
    u32 k = ew_count++, j;
    if ((num_rec(a->ty) && num_rec(b->ty) && a->ty != b->ty) || (!num_rec(a->ty) && !ty_isnum(a->ty)) ||
        (!num_rec(b->ty) && !ty_isnum(b->ty)))
        ml_error(n, "'%s' of %s and %s", h, tyname(a->ty), tyname(b->ty));
    node_add(d, form(n, "=", ew_sym(n, "_a%u", k), a));
    node_add(d, form(n, "=", ew_sym(n, "_b%u", k), b));
    r = form(n, intern_str(t->name), 0, 0);
    for (j = 0; j < t->nf; j++) {
        Node *x = num_rec(a->ty) ? form(n, ".", ew_sym(n, "_a%u", k), node_sym(intern_str(t->fname[j]), n->line, n->col)) : ew_sym(n, "_a%u", k);
        Node *y = num_rec(b->ty) ? form(n, ".", ew_sym(n, "_b%u", k), node_sym(intern_str(t->fname[j]), n->line, n->col)) : ew_sym(n, "_b%u", k);
        node_add(r, form(n, h, x, y));
    }
    node_add(d, r);
    *n = *d;
    return chk(c, n);
}

/* [a b c] = e (or a b c = e in a function): e once, then a = e[0], b = e[1] ... of a slice or an array, or its
   fields in order of a record; _ takes nothing */
static Ty *destructure(Cx *c, Node *n)
{
    Node *l = n->kid[1], *e = n->kid[2], *d = form(n, "do", 0, 0), *x;
    u32 k = ew_count++, j, from = is_sym(l->kid[0], "ar") ? 1 : 0;
    Ty *t = chk(c, e), *at = node_aty(e);
    int rec = t->k == K_REC && !t->slice && !t->map && !t->lam;
    need_value(e);
    if (!rec && !t->slice && at->k != K_ARR)
        ml_error(e, "[a b] = e takes a slice, an array or a record, not %s", tyname(t));
    if (rec && l->n - from > t->nf)
        ml_error(n, "%s has %lu field%s", tyname(t), (unsigned long)t->nf, t->nf == 1 ? "" : "s");
    if (at->k == K_ARR && l->n - from > at->n)
        ml_error(n, "%s has %lu element%s", tyname(at), (unsigned long)at->n, at->n == 1 ? "" : "s");
    node_add(d, form(n, "=", ew_sym(n, "_d%u", k), at->k == K_ARR && e->k != N_LIST ? e : e));
    for (j = from; j < l->n; j++) {
        if (is_sym(l->kid[j], "_"))
            continue;
        if (rec)
            x = form(n, ".", ew_sym(n, "_d%u", k), node_sym(intern_str(t->fname[j - from]), n->line, n->col));
        else {
            Node *i = node_new(N_INT, n->line, n->col);
            i->i = j - from;
            x = form(n, "[]", ew_sym(n, "_d%u", k), i);
        }
        node_add(d, form(n, "=", l->kid[j], x));
    }
    *n = *d;
    chk(c, n);
    return set(n, t_void, 0);
}

/* whether every operand of n is text: a []u8, or a string */
static int is_text(Cx *c, Node *n)
{
    u32 k;
    for (k = 1; k < n->n; k++)
        if (n->kid[k]->k != N_STR && chk(c, n->kid[k]) != ty_slice(t_u8))
            return 0;
    return 1;
}

/* sum(e), e element by element (std's sum): no slice made, the elements added as they come:
     (do binds... (= _rK (: 0 T)) (@ _iK (.. 0 _nK) (+= _rK e_i)) _rK); 0 when e's elements are not numbers */
static Ty *ew_sum(Cx *c, Node *n)
{
    Node *d = form(n, "do", 0, 0), *len = 0, *e;
    Ty *t;
    int lit;
    u32 k = ew_count++;
    e = ew_elem(c, n->kid[1], d, k, &len, &t, &lit);
    if (!ty_isnum(t))
        return 0;
    if (lit)
        t = declared_type(n->kid[1]);
    if (ty_isint(t) && t->sz < 8) /* (as std's sum: small integers add up in an i64) */
        t = t_i64;
    node_add(d, form(n, "=", ew_sym(n, "_r%u", k), form(n, ":", node_new(N_INT, n->line, n->col), ty_node(n, t))));
    node_add(d, form(n, "@", ew_sym(n, "_i%u", k), form(n, "..", node_new(N_INT, n->line, n->col), ew_sym(n, "_n%u", k))));
    node_add(d->kid[d->n - 1], form(n, "+=", ew_sym(n, "_r%u", k), e));
    node_add(d, ew_sym(n, "_r%u", k));
    *n = *d;
    return chk(c, n);
}

static Ty *chk(Cx *c, Node *n)
{
    switch (n->k) {
    case N_INT:
        return set(n, t_i64, 1);
    case N_FLT:
        return set(n, t_f64, 1);
    case N_STR:
        return set(n, ty_ptr(t_u8), 0);
    case N_SYM: {
        const char *s = intern_str(n->sym);
        Fn *f0 = lookup(c->fn, n->sym) ? 0 : fn_find(n->sym);
        /* a bare br, co, ^, pr, or name of a function of no parameters, is a call of it: hi is hi() */
        if (strcmp(s, "br") == 0 || strcmp(s, "co") == 0 || strcmp(s, "^") == 0 || strcmp(s, "pr") == 0 ||
            strcmp(s, "sync") == 0 || (f0 && f0->nparams == 0 && !f0->kernel)) {
            Node *l = node_list(n->line, n->col);
            Ty *t;
            node_add(l, node_sym(s, n->line, n->col));
            t = chk_list(c, l);
            *n = *l; /* the bare word is the form of it */
            return t;
        }
        n->var = lookup(c->fn, n->sym);
        if (!n->var && !fn_find(n->sym) && c->fn && c->fn->kernel) {
            u32 k;
            for (k = 0; specials[k]; k++)
                if (strcmp(s, specials[k]) == 0) {
                    n->i = k + 1;
                    return set(n, t_i32, 0);
                }
        }
        if (!n->var) {
            if (fn_find(n->sym) && fn_find(n->sym)->kernel)
                ml_error(n, "'%s' is a kernel: go %s grid block args...", s, s);
            if (fn_find(n->sym)) { /* f: its address */
                n->fn = fn_find(n->sym);
                n->fn->used = 1;
                return set(n, fn_type(n->fn), 0);
            }
            ml_error(n, "'%s' is not defined", s);
        }
        return set(n, n->var->ty->k == K_ARR ? ty_ptr(n->var->ty->b) : n->var->ty, 0);
    }
    default:
        return chk_list(c, n);
    }
}

/* ---- functions ---- */

/* the functions being checked, innermost last: an error in a copy of a generic function says which call made it */
static Fn *checking[256];
static u32 nchecking;

static void error_more(void)
{
    u32 k, said = 0;
    for (k = nchecking; k-- > 0 && said < 4;) {
        Fn *f = checking[k];
        Node *a = f->made_at;
        if (!f->of || !a)
            continue;
        fprintf(stderr, "%s:%lu:%lu: note: in %s%s%s, for this call\n", ml_files[a->file] ? ml_files[a->file] : src_name,
                (unsigned long)a->line, (unsigned long)a->col, f->lambda ? "a lambda" : "'",
                f->lambda ? "" : intern_str(f->of->name), f->lambda ? "" : "'");
        said++;
    }
}

static void check_fn(Fn *f)
{
    Cx c;
    Node *d = f->def;
    u32 k;
    Ty *last = t_void;
    Node *lastn = 0;
    u32 file = fn_file;
    memset(&c, 0, sizeof c);
    c.fn = f;
    f->state = 1;
    ml_error_more = error_more;
    if (nchecking < 256)
        checking[nchecking] = f;
    nchecking++;
    fn_file = d->file;
    ml_cur_file = d->file; /* (what the checker makes is of the function's file, in its errors) */
    for (k = 3; k < d->n; k++) {
        last = chk(&c, d->kid[k]);
        lastn = d->kid[k];
    }
    if (!f->ret_said) {
        Ty *t = f->rets;
        int is_main = strcmp(intern_str(f->name), "main") == 0;
        if (lastn && last->k != K_VOID && !is_main) {
            Ty *lt = lastn->lit ? declared_type(lastn) : last;
            t = t ? ty_unify(t, 0, lt, 0) : lt;
            if (t->k == K_VOID)
                ml_error(lastn, "'%s' returns values of different types", intern_str(f->name));
        }
        f->ret = is_main ? t_i32 : t ? t : t_void;
    }
    f->state = 2;
    nchecking--;
    fn_file = file;
    ml_cur_file = file == 0xffff ? 0 : file;
}

static Ty *fn_ret(Fn *f)
{
    if (f->ret)
        return f->ret;
    if (f->state == 1) {
        f->guessed = 1; /* recursion while what it returns is worked out: i64 for now, checked again below */
        return t_i64;
    }
    check_fn(f);
    return f->ret;
}

/* name or name:T */
static u32 decl_name(Node *n, Ty **t, Ty *dflt)
{
    if (n->k == N_SYM) {
        *t = dflt;
        return n->sym;
    }
    if (head(n) && strcmp(head(n), ":") == 0 && n->kid[1]->k == N_SYM) {
        *t = ml_type(n->kid[2]);
        return n->kid[1]->sym;
    }
    ml_error(n, "a name or name:type expected");
    return 0;
}

static Fn *fn_add(u32 name, Node *at)
{
    Fn *f, **pp;
    int shared = 0;
    for (f = fns; f; f = f->next)
        if (f->name == name && !f->ext) {
            if (f->file == at->file)
                ml_error(at, "'%s' is defined twice", intern_str(name));
            f->shared = shared = 1; /* (each file's calls are of its own) */
        }
    f = fn_any(name);
    if (f && f->ext) { /* a declaration of the program's replaces the prelude's */
        for (pp = &fns; *pp != f; pp = &(*pp)->next)
            ;
        *pp = f->next;
    }
    f = (Fn *)xmalloc(sizeof(Fn));
    memset(f, 0, sizeof *f);
    f->name = name;
    f->file = at->file;
    f->shared = (u8)shared;
    for (pp = &fns; *pp; pp = &(*pp)->next)
        ;
    *pp = f;
    return f;
}

static void declare_params(Fn *f, Node *list, u32 from, int is_ext)
{
    u32 k;
    f->pname = (u32 *)xmalloc((list->n + 1) * sizeof(u32));
    f->pty = (Ty **)xmalloc((list->n + 1) * sizeof(Ty *));
    for (k = from; k < list->n; k++) {
        Ty *t;
        u32 nm;
        if (is_sym(list->kid[k], "...")) {
            if (k + 1 != list->n)
                ml_error(list->kid[k], "'...' comes last");
            f->variadic = 1;
            break;
        }
        nm = decl_name(list->kid[k], &t, t_i64);
        if (t->k == K_VOID || t->k == K_ARR || (is_ext && t->k == K_REC))
            ml_error(list->kid[k], "a parameter of %s%s", tyname(t), is_ext ? " in C's calling convention" : "");
        f->pname[f->nparams] = nm;
        f->pty[f->nparams++] = t;
        if (!is_ext) {
            Var *v = var_find(f, nm);
            if (v && !v->global)
                ml_error(list->kid[k], "'%s' is a parameter twice", intern_str(nm));
            v = var_new(&f->vars, nm, t);
            v->param = 1;
        }
    }
}

static void const_init(Node *n)
{
    Cx c;
    memset(&c, 0, sizeof c);
    chk(&c, n);
}

/* A lambda whose type a function returns, or a global holds, outlives the function that made it: what it captured
   is boxed (in the heap from the start of that function), and its env is malloc'd. */
static void escapes(Ty *t)
{
    Fn *tf;
    u32 k;
    if (!t || !t->lam || t->lamfn->esc)
        return;
    tf = t->lamfn->of ? t->lamfn->of : t->lamfn;
    tf->esc = t->lamfn->esc = 1;
    for (k = 0; k < tf->ncapv; k++) {
        Var *v = tf->capv[k];
        while (v->cap && v->capof)
            v = v->capof;
        v->boxed = 1;
    }
}

void check_program(Node *top)
{
    u32 k;
    Fn *f;
    /* the records first, in order: a field's type is a record defined above, or a pointer to any */
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        if (head(n) && strcmp(head(n), "rec") == 0) {
            Ty *r;
            if (n->n < 2 || n->kid[1]->k != N_SYM)
                ml_error(n, "rec Name field:T ...");
            if (rec_find(n->kid[1]->sym) || is_keyword(n->kid[1]->sym))
                ml_error(n->kid[1], "'%s' is defined twice", intern_str(n->kid[1]->sym));
            r = (Ty *)xmalloc(sizeof(Ty));
            memset(r, 0, sizeof *r);
            r->k = K_REC;
            r->name = n->kid[1]->sym;
            r->next = recs;
            recs = r;
        }
    }
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        Ty *r;
        u32 j;
        if (!(head(n) && strcmp(head(n), "rec") == 0))
            continue;
        r = rec_find(n->kid[1]->sym);
        r->fname = (u32 *)xmalloc(n->n * sizeof(u32));
        r->fty = (Ty **)xmalloc(n->n * sizeof(Ty *));
        r->foff = (u64 *)xmalloc(n->n * sizeof(u64));
        r->align = 1;
        for (j = 2; j < n->n; j++) {
            Ty *ft;
            u32 nm = decl_name(n->kid[j], &ft, t_i64);
            u32 al;
            if (ft->k == K_VOID || (ft->k == K_REC && !ft->done) || (ft->k == K_ARR && ft->b->k == K_REC && !ft->b->done))
                ml_error(n->kid[j], ft == r ? "a record cannot hold itself: a pointer to it, *%s, can" : "a field of %s",
                         ft == r ? intern_str(r->name) : ft->k == K_VOID ? "v" : "a record defined further down");
            if (ty_field(r, nm) >= 0)
                ml_error(n->kid[j], "'%s' is a field twice", intern_str(nm));
            al = ty_align(ft);
            r->size = (r->size + al - 1) / al * al;
            r->fname[r->nf] = nm;
            r->fty[r->nf] = ft;
            r->foff[r->nf++] = r->size;
            r->size += ty_size(ft);
            if (al > r->align)
                r->align = al;
        }
        r->size = (r->size + r->align - 1) / r->align * r->align;
        r->done = 1;
    }
    /* the names next: functions and globals may be used before they are defined */
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        const char *h = head(n);
        if (h && (strcmp(h, "fn") == 0 || strcmp(h, "gpu") == 0)) {
            Ty *rt;
            u32 name, j;
            if (n->n < 3 || n->kid[2]->k != N_LIST)
                ml_error(n, "(%s name (params) body...)", h);
            name = decl_name(n->kid[1], &rt, 0);
            if (is_keyword(name))
                ml_error(n->kid[1], "'%s' is a keyword", intern_str(name));
            f = fn_add(name, n);
            f->def = n;
            f->ret = rt;
            f->ret_said = rt != 0;
            declare_params(f, n->kid[2], 0, 0);
            for (j = 0; j < f->nparams && j < 64; j++)
                    if (n->kid[2]->kid[j]->k == N_SYM)
                        f->untyped |= (u64)1 << j;
            if (f->variadic)
                ml_error(n, "functions of microlang do not take '...' yet");
            if (h[0] == 'g') {
                if (rt && rt->k != K_VOID)
                    ml_error(n->kid[1], "a kernel returns nothing");
                f->kernel = 1;
                f->ret = t_void;
                f->ret_said = 1;
                for (j = 0; j < f->nparams; j++)
                    if (f->pty[j]->k == K_REC)
                        ml_error(n->kid[2]->kid[j], "a kernel takes numbers and pointers, not %s", tyname(f->pty[j]));
            }
        } else if (h && strcmp(h, "ext") == 0) {
            Ty *rt;
            u32 name;
            if (n->n < 2)
                ml_error(n, "ext name:T params...");
            name = decl_name(n->kid[1], &rt, t_i32);
            f = fn_add(name, n);
            f->ext = 1;
            f->ret = rt;
            f->ret_said = 1;
            f->state = 2;
            f->def = n;
            declare_params(f, n, 2, 1);
        } else if (h && strcmp(h, "=") == 0 && n->n == 3) {
            Ty *t;
            u32 name = decl_name(n->kid[1], &t, 0);
            Var *v;
            const_init(n->kid[2]);
            if (!t)
                t = declared_type(n->kid[2]);
            if (glob_in(name, n->file))
                ml_error(n, "'%s' is defined twice", intern_str(name));
            v = var_new(&globals, name, t);
            v->global = 1;
            v->file = n->file;
            n->var = v;
            can_assign(n->kid[2], t, n->kid[2]->ty);
            if (n->kid[1]->k == N_SYM)
                n->kid[1]->var = v;
        } else if (h && strcmp(h, ":") == 0 && n->n == 3 && n->kid[1]->k == N_SYM) {
            Ty *t = ml_type(n->kid[2]);
            Var *v;
            if (t->k == K_VOID)
                ml_error(n, "a variable of v");
            if (glob_in(n->kid[1]->sym, n->file))
                ml_error(n, "'%s' is defined twice", intern_str(n->kid[1]->sym));
            v = var_new(&globals, n->kid[1]->sym, t);
            v->global = 1;
            v->file = n->file;
            n->var = v;
        } else if (h && strcmp(h, "rec") == 0) {
            ;
        } else
            ml_error(n, "the top level holds records (rec Name field:T ...), functions (name params = body), globals (name = constant, name:T) and ext");
    }
    f = fn_find(intern_cstr("main")); /* (first: a script's globals are made by its statements) */
    if (f && !f->ext && f->state == 0)
        check_fn(f);
    for (f = fns; f; f = f->next)
        if (!f->ext && f->state == 0 && (!f->untyped || f->used))
            check_fn(f);
    /* a guess that was wrong: everything again, now that what each function returns is known */
    for (k = 0; k < 4; k++) {
        int wrong = 0;
        for (f = fns; f; f = f->next)
            wrong |= f->guessed && f->ret != t_i64;
        if (!wrong)
            break;
        for (f = fns; f; f = f->next)
            if (!f->ext) {
                f->guessed = 0;
                f->state = 0;
                f->rets = 0;
                f->has_ret = 0;
            }
        for (f = fns; f; f = f->next)
            if (!f->ext && f->state == 0 && (!f->untyped || f->used))
                check_fn(f);
    }
    {
        Var *v;
        for (f = fns; f; f = f->next)
            if (!f->ext && f->state == 2)
                escapes(f->ret);
        for (v = globals; v; v = v->next)
            escapes(v->ty);
    }
}
