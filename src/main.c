/* ml: the microlang compiler.

     ml prog.ml              compile and link to a.out
     ml prog.ml -o prog      ... to prog
     ml -c prog.ml [-o x.o]  an object file
     ml -r prog.ml [args]    compile, run, exit with its status
     ml --sx prog.ml         the program as s-expressions (what the reader made of it)
     ml --ex prog.ml         ... with its macros expanded
     ml --ir prog.ml         mcc's IR of each function, optimised
     ml -O0 / -O1 / -O2      as mcc's

   Linking is mcc's (ML_MCC, else the mcc this was built against): the object and the C library. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ml.h"
#include "cc.h"

/* what mcc's driver (its main.c, not linked here) defines for the rest of it */
int opt_san, opt_san_trap, opt_san_norecover = SAN_UNREACH | SAN_RETURN | SAN_ADDRESS;
int opt_pic, opt_tls_model, opt_vis_hidden, opt_interpose = 1;
const char *opt_ptx_out;
int opt_ptx_raw;
int opt_ptx_pack = 2;
const char *opt_ptx_file;
char opt_cuda_target[24] = "sm_86";
int opt_cuda_sass;
int opt_fmad = 1;
int opt_fastmath;

#ifndef ML_MCC
#define ML_MCC "mcc"
#endif

/* The C library as microlang sees it; a program's own ext of the same name replaces these. */
static const char *const prelude[] = {
    "ext printf:i32 f:*u8 ...",
    "ext puts:i32 s:*u8",
    "ext putchar:i32 c:i32",
    "ext getchar:i32",
    "ext malloc:*u8 n:u64",
    "ext calloc:*u8 n:u64 m:u64",
    "ext realloc:*u8 p:*u8 n:u64",
    "ext free:v p:*u8",
    "ext memcpy:*u8 d:*u8 s:*u8 n:u64",
    "ext memset:*u8 d:*u8 c:i32 n:u64",
    "ext memcmp:i32 a:*u8 b:*u8 n:u64",
    "ext strlen:u64 s:*u8",
    "ext strcmp:i32 a:*u8 b:*u8",
    "ext atoi:i32 s:*u8",
    "ext atol:i64 s:*u8",
    "ext exit:v c:i32",
    "ext abs:i32 x:i32",
    "ext sqrt:f x:f",
    "ext sin:f x:f",
    "ext cos:f x:f",
    "ext exp:f x:f",
    "ext log:f x:f",
    "ext pow:f x:f y:f",
    "ext fabs:f x:f",
    "ext floor:f x:f",
    /* hs x: _hsb of a slice's bytes (FNV-1a), _hsi of a number (splitmix's finish); == of slices: _eqs */
    "_hsb p n =",
    "  x:u = 1469598103934665603",
    "  @ i 0..n: x = (x ^ p[i]) * 1099511628211",
    "  x",
    "_hsi x =",
    "  x = (x ^ (x>>30)) * 0xbf58476d1ce4e5b9",
    "  x = (x ^ (x>>27)) * 0x94d049bb133111eb",
    "  x ^ (x>>31)",
    "_cs p:*u8 = p[0..strlen(p)]", /* a *u8 where a []u8 is wanted */
    /* a + b of text: the two joined, new (one more byte, a 0, after them: C can take it) */
    "_cat a:[]u8 b:[]u8 =",
    "  s = a",
    "  s.p = malloc a.n+b.n+1",
    "  memcpy s.p a.p a.n",
    "  memcpy s.p+a.n b.p b.n",
    "  s.n = a.n+b.n",
    "  s.p[s.n] = 0",
    "  s",
    "_eqs a b = a.n == b.n && memcmp(a.p b.p a.n*sz(a[0])) == 0",
    /* < > <= >= of slices: (_cmp a b) against 0, element by element, then the shorter first */
    "_cmp a b =",
    "  @ i 0..(? a.n < b.n a.n b.n): ? a[i] != b[i]: ^(? a[i] < b[i] -1 1)",
    "  a.n - b.n",
    /* d[k] is *_mat(&d k): open addressing, linear probing; h is the hash with its low bit set, 0 a free place;
       at half full the places double */
    "_mat d k =",
    "  ? d.n*2 >= d.c: _mgr d",
    "  h = hs(k) | 1",
    "  m = d.c-1",
    "  i = h & m",
    "  @ d.p[i].h",
    "    ? d.p[i].h == h && d.p[i].k == k: ^&d.p[i].v",
    "    i = (i+1) & m",
    "  memset(&d.p[i] 0 sz(d.p[0]))",
    "  d.p[i].h = h",
    "  d.p[i].k = k",
    "  d.n += 1",
    "  &d.p[i].v",
    "_mgr d =",
    "  o = d.p",
    "  oc = d.c",
    "  d.c = ? oc oc*2 8",
    "  d.p = calloc(d.c sz(o[0]))",
    "  @ j 0..oc",
    "    ? o[j].h:",
    "      i = o[j].h & (d.c-1)",
    "      @ d.p[i].h: i = (i+1) & (d.c-1)",
    "      d.p[i] = o[j]",
    "  free o",
    0};

/* The top-level forms of the file at path into out, a file it uses (use name, use "path") in its place, each file
   once; a used file's name is taken from where the file that uses it is */
static int mentions(Node *n, u32 sym)
{
    u32 k;
    if (n->k == N_SYM)
        return n->sym == sym;
    if (n->k == N_LIST && n->n == 3 && is_sym(n->kid[0], ".")) /* (a field's name is not a variable's) */
        return mentions(n->kid[1], sym);
    for (k = 0; n->k == N_LIST && k < n->n; k++)
        if (mentions(n->kid[k], sym))
            return 1;
    return 0;
}

static u32 decl_sym(Node *n);

/* whether a function (or kernel, or macro) of defs uses sym as a name of the file's: not as a parameter of its own */
static int uses_name(Node *defs, u32 sym)
{
    u32 k, j;
    for (k = 0; k < defs->n; k++) {
        Node *d = defs->kid[k];
        int param = 0;
        if (d->n >= 3 && d->kid[2]->k == N_LIST)
            for (j = 0; j < d->kid[2]->n; j++)
                param |= decl_sym(d->kid[2]->kid[j]) == sym ||
                         (d->kid[2]->kid[j]->k == N_LIST && d->kid[2]->kid[j]->n == 2 && decl_sym(d->kid[2]->kid[j]->kid[1]) == sym);
        if (!param && mentions(d, sym) && decl_sym(d->kid[1]) != sym)
            return 1;
    }
    return 0;
}

static u32 decl_sym(Node *n)
{
    if (n->k == N_SYM)
        return n->sym;
    if (n->k == N_LIST && n->n == 3 && is_sym(n->kid[0], ":") && n->kid[1]->k == N_SYM)
        return n->kid[1]->sym;
    return 0;
}

/* d[k] op= v and push &d x make d (a map, a slice) where d is a new name: in a script, when a function uses d, it is
   made a global, (gd d) said first */
static u32 gd_seen[256], ngd;

static void made_here(Node *body, Node *n, Node *fns_)
{
    u32 k, d = 0;
    const char *h;
    if (n->k != N_LIST || !n->n)
        return;
    h = n->kid[0]->k == N_SYM ? intern_str(n->kid[0]->sym) : "";
    if (n->n == 3 && h[0] && h[strlen(h) - 1] == '=' && strcmp(h, "==") && strcmp(h, "!=") && strcmp(h, "<=") &&
        strcmp(h, ">=") && n->kid[1]->k == N_LIST && n->kid[1]->n == 3 && is_sym(n->kid[1]->kid[0], "[]") &&
        n->kid[1]->kid[1]->k == N_SYM)
        d = n->kid[1]->kid[1]->sym;
    if (n->n == 3 && strcmp(h, "push") == 0 && n->kid[1]->k == N_LIST && n->kid[1]->n == 2 && is_sym(n->kid[1]->kid[0], "&") &&
        n->kid[1]->kid[1]->k == N_SYM)
        d = n->kid[1]->kid[1]->sym;
    if (n->n == 3 && strcmp(h, "push") == 0 && n->kid[1]->k == N_LIST && n->kid[1]->n == 2 && is_sym(n->kid[1]->kid[0], "&") &&
        n->kid[1]->kid[1]->k == N_LIST && n->kid[1]->kid[1]->n == 3 && is_sym(n->kid[1]->kid[1]->kid[0], "[]") &&
        n->kid[1]->kid[1]->kid[1]->k == N_SYM)
        d = n->kid[1]->kid[1]->kid[1]->sym;
    if (d && uses_name(fns_, d)) {
        for (k = 0; k < ngd && gd_seen[k] != d; k++)
            ;
        if (k == ngd && ngd < 256) {
            Node *g = node_list(n->line, n->col);
            gd_seen[ngd++] = d;
            node_add(g, node_sym("gd", n->line, n->col));
            node_add(g, node_sym(intern_str(d), n->line, n->col));
            node_add(body, g);
        }
    }
    for (k = 0; k < n->n; k++)
        made_here(body, n->kid[k], fns_);
}

/* A file of statements is a script: without a main of its own, what is not a definition is main's body, in order.
   name = expr there is an assignment (not a function of no parameters), and name = constant and name:T are main's
   variables, unless a function of the file uses them (then they stay globals). */
static Node *script(Node *top)
{
    Node *out = node_list(1, 1), *body = 0, *fns_ = node_list(1, 1);
    u32 k;
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        if (n->k == N_LIST && n->n >= 2 && (is_sym(n->kid[0], "fn") || is_sym(n->kid[0], "gpu")) && decl_sym(n->kid[1]) &&
            intern_cstr("main") == decl_sym(n->kid[1]))
            return top;
        if (n->k == N_LIST && n->n && (is_sym(n->kid[0], "fn") || is_sym(n->kid[0], "gpu") || is_sym(n->kid[0], "mac")) && !n->op)
            node_add(fns_, n);
    }
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k], *h = n->k == N_LIST && n->n ? n->kid[0] : 0;
        Node *st = 0;
        if (h && is_sym(h, "fn") && n->op && n->n == 4 && n->kid[2]->k == N_LIST && n->kid[2]->n == 0) {
            /* name = expr: an assignment; of a global, (gl name expr), when a function uses the name */
            st = node_list(n->line, n->col);
            node_add(st, node_sym(uses_name(fns_, decl_sym(n->kid[1])) ? "gl" : "=", n->line, n->col));
            node_add(st, n->kid[1]);
            node_add(st, n->kid[3]);
        } else if (h && (is_sym(h, "=") || is_sym(h, ":")) && n->n == 3 && decl_sym(is_sym(h, ":") ? n : n->kid[1])) {
            if (!uses_name(fns_, decl_sym(is_sym(h, ":") ? n : n->kid[1])))
                st = n;
        } else if (!(h && (is_sym(h, "fn") || is_sym(h, "gpu") || is_sym(h, "rec") || is_sym(h, "mac") || is_sym(h, "ext") ||
                           is_sym(h, "use"))))
            st = n;
        if (!st) {
            node_add(out, n);
            continue;
        }
        if (!body) {
            body = node_list(n->line, n->col);
            node_add(body, node_sym("fn", n->line, n->col));
            node_add(body, node_sym("main", n->line, n->col));
            node_add(body, node_list(n->line, n->col));
        }
        made_here(body, st, fns_);
        node_add(body, st);
    }
    if (!body)
        return top;
    node_add(out, body);
    return out;
}

#ifndef ML_LIB
#define ML_LIB ""
#endif
static const char *lib; /* ML_LIB in the environment, or the lib/ of the tree ml was built in */

static u32 load(const char *path, Node *at, Node *out)
{
    u32 k, prev = ml_cur_file, self;
    const char *prev_name = src_name;
    size_t len;
    char *text;
    Node *top;
    for (k = 1; k < ml_nfiles; k++)
        if (strcmp(ml_files[k], path) == 0)
            return k;
    text = (char *)os_read_file(path, &len);
    if (!text && lib && *lib) {
        /* use std: microlang's own library */
        const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
        char *lp = (char *)xmalloc(strlen(lib) + strlen(base) + 2);
        sprintf(lp, "%s/%s", lib, base);
        for (k = 1; k < ml_nfiles; k++)
            if (strcmp(ml_files[k], lp) == 0)
                return k;
        text = (char *)os_read_file(lp, &len);
        if (text)
            path = lp;
    }
    if (!text) {
        if (at)
            ml_error(at, "cannot read %s", path);
        fprintf(stderr, "ml: cannot read %s\n", path);
        exit(1);
    }
    if (ml_nfiles == 256)
        ml_error(at, "too many files");
    ml_files[ml_nfiles] = src_name = path;
    self = ml_cur_file = ml_nfiles++;
    top = ml_read(text, len);
    if (!at) { /* (the program's own file: it uses std, as if it began with use std) */
        Node *t = node_list(1, 1), *u = node_list(1, 1);
        node_add(u, node_sym("use", 1, 1));
        node_add(u, node_sym("std", 1, 1));
        node_add(t, u);
        for (k = 0; k < top->n; k++)
            node_add(t, top->kid[k]);
        top = script(t);
    }
    ml_cur_file = prev;
    src_name = prev_name;
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        u32 j;
        if (!(n->k == N_LIST && n->n && is_sym(n->kid[0], "use"))) {
            node_add(out, n);
            continue;
        }
        for (j = 1; j < n->n; j++) {
            Node *u = n->kid[j];
            const char *name = u->k == N_STR ? u->s : u->k == N_SYM ? intern_str(u->sym) : 0;
            const char *sl = strrchr(path, '/');
            char *full;
            if (!name)
                ml_error(u, "use name, or use \"path\"");
            full = (char *)xmalloc(strlen(path) + strlen(name) + 8);
            if (name[0] == '/' || !sl)
                full[0] = 0;
            else {
                memcpy(full, path, (size_t)(sl - path) + 1);
                full[sl - path + 1] = 0;
            }
            strcat(full, name);
            if (u->k == N_SYM)
                strcat(full, ".ml");
            {
                u32 d = load(full, u, out), w;
                ml_deps[self][d >> 3] |= (u8)(1 << (d & 7)); /* (what a file uses, it sees: and what that uses) */
                for (w = 0; w < 32; w++)
                    ml_deps[self][w] |= ml_deps[d][w];
            }
        }
    }
    return self;
}

static void usage(void)
{
    fprintf(stderr, "usage: ml [-c | -r | --sx | --ex | --ir] [-o out] [--ptx file.ptx] [-O0|-O1|-O2] [-g] [--target=aarch64-linux|arm64-macos] file.ml [args for -r]\n");
    exit(2);
}

static int run(const char *cmd)
{
    int st = system(cmd);
    if (st == -1)
        return 127;
    return st > 255 ? st >> 8 : st;
}

int main(int argc, char **argv)
{
    const char *in = 0, *out = 0, *mcc = getenv("ML_MCC");
    int compile_only = 0, sx = 0, dump_ir = 0, run_it = 0, gpu = 0, i, k;
    const char *target = 0;
    size_t len;
    u8 *text;
    Node *pre, *top, *all;
    Obj *o;
    Buf b;
    char *obj_path, *cmd;
    int argi = argc;
    if (!mcc || !*mcc)
        mcc = ML_MCC;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-c") == 0)
            compile_only = 1;
        else if (strcmp(a, "-r") == 0)
            run_it = 1;
        else if (strcmp(a, "--sx") == 0)
            sx = 1;
        else if (strcmp(a, "--ex") == 0)
            sx = 2;
        else if (strcmp(a, "--ir") == 0)
            dump_ir = 1;
        else if (strcmp(a, "--ptx") == 0 && i + 1 < argc)
            opt_ptx_out = argv[++i]; /* the kernels' PTX, as text */
        else if (strcmp(a, "-o") == 0 && i + 1 < argc)
            out = argv[++i];
        else if (strncmp(a, "--target=", 9) == 0) {
            /* another machine: aarch64 (arm64) Linux, or arm64 macOS (apple, macos, darwin); x86_64 is this one */
            target = a + 9;
            opt_arch = strncmp(target, "x86_64", 6) == 0 || strncmp(target, "amd64", 5) == 0 ? ARCH_X64 : ARCH_ARM64;
            opt_target = strstr(target, "apple") || strstr(target, "macos") || strstr(target, "darwin") ? TARGET_MACOS
                                                                                                        : TARGET_LINUX;
            if (opt_arch == ARCH_X64 && opt_target == TARGET_MACOS)
                usage();
        } else if (strcmp(a, "-g") == 0)
            opt_debug = 1; /* line tables: a debugger's breakpoints and backtraces by ml's lines */
        else if (strcmp(a, "-O0") == 0)
            opt_level = 0;
        else if (strcmp(a, "-O1") == 0)
            opt_level = 1;
        else if (strcmp(a, "-O2") == 0 || strcmp(a, "-O3") == 0 || strcmp(a, "-O") == 0)
            opt_level = 3;
        else if (a[0] == '-' && a[1])
            usage();
        else if (!in) {
            in = a;
            argi = i + 1;
            if (run_it)
                break; /* (what follows is the program's) */
        } else
            usage();
    }
    if (!in)
        usage();
    if (!run_it)
        argi = argc;

    src_name = "<prelude>";
    memset(&b, 0, sizeof b);
    for (k = 0; prelude[k]; k++) {
        buf_put(&b, prelude[k], strlen(prelude[k]));
        buf_u8(&b, '\n');
    }
    lib = getenv("ML_LIB") ? getenv("ML_LIB") : ML_LIB;
    ml_files[0] = "<prelude>";
    ml_nfiles = 1;
    pre = ml_read((const char *)b.p, b.len);
    top = node_list(1, 1);
    if (sx == 1) { /* the file as it is: its uses stay uses */
        text = os_read_file(in, &len);
        if (!text) {
            fprintf(stderr, "ml: cannot read %s\n", in);
            return 1;
        }
        ml_files[1] = src_name = in;
        ml_cur_file = ml_nfiles++;
        top = script(ml_read((const char *)text, len));
    } else
        load(in, 0, top);
    if (sx == 2)
        top = ml_expand(top);
    if (sx) {
        memset(&b, 0, sizeof b);
        for (k = 0; k < (int)top->n; k++) {
            sx_print(top->kid[k], &b);
            buf_u8(&b, '\n');
        }
        fwrite(b.p, 1, b.len, stdout);
        return 0;
    }
    all = node_list(1, 1);
    for (k = 0; k < (int)pre->n; k++)
        node_add(all, pre->kid[k]);
    for (k = 0; k < (int)top->n; k++)
        node_add(all, top->kid[k]);
    all = ml_expand(all);
    check_program(all);
    if (!fn_find(intern_cstr("main")) && !compile_only && !dump_ir) {
        fprintf(stderr, "%s: error: no main\n", in);
        return 1;
    }
    o = obj_new(in);
    if (opt_debug) {
        static Arena types; /* (mcc's C types: the debugger's names of ml's) */
        type_init(&types);
        dwarf_reset(in);
    }
    gas_begin(o); /* (as: inline assembly, assembled where it stands) */
    gpu = gen_program(all, o, dump_ir);
    if (dump_ir)
        return 0;
    gas_end();
    if (opt_debug)
        dwarf_finish(o);
    memset(&b, 0, sizeof b);
    if (opt_target == TARGET_MACOS)
        macho_write_obj(&b, o);
    else
        elf_write_obj(&b, o);
    if (compile_only) {
        const char *path = out;
        if (!path) {
            const char *base = strrchr(in, '/') ? strrchr(in, '/') + 1 : in;
            char *pth = (char *)xmalloc(strlen(base) + 3);
            char *dot;
            strcpy(pth, base);
            dot = strrchr(pth, '.');
            if (dot)
                *dot = 0;
            strcat(pth, ".o");
            path = pth;
        }
        os_write_file(path, b.p, b.len, 0);
        return 0;
    }
    if (!out)
        out = run_it ? 0 : "a.out";
    obj_path = (char *)xmalloc(strlen(out ? out : in) + 32);
    sprintf(obj_path, "%s.ml%d.o", out ? out : in, os_getpid());
    os_write_file(obj_path, b.p, b.len, 0);
    {
        size_t n = strlen(mcc) * 2 + strlen(obj_path) * 3 + 180 + (target ? strlen(target) : 0);
        char *exe = 0;
        if (run_it) {
            exe = (char *)xmalloc(strlen(obj_path) + 8);
            sprintf(exe, "%s.exe", obj_path);
        }
        cmd = (char *)xmalloc(n + (exe ? strlen(exe) : strlen(out)));
        if (gpu && target)
            die("kernels are for this machine (x86-64 Linux), not --target=%s", target);
        if (gpu) {
            /* kernels: the CUDA run time of mcc (mcuda), from beside mcc, with mcc's own C library */
            char *dir = (char *)xmalloc(strlen(mcc) + 1), *sl;
            strcpy(dir, mcc);
            sl = strrchr(dir, '/');
            if (sl)
                *sl = 0;
            else
                strcpy(dir, ".");
            sprintf(cmd, "'%s' --target=x86_64-linux-gnu -mno-glibc '%s' -o '%s' -L'%s/linux-x64/cuda/lib' -lcudart -lm", mcc,
                    obj_path, exe ? exe : out, dir);
            free(dir);
        } else
            sprintf(cmd, "'%s'%s%s%s '%s' -o '%s' -lm", mcc, target ? " '--target=" : "", target ? target : "",
                    target ? "'" : "", obj_path, exe ? exe : out);
        sprintf(cmd + strlen(cmd), " 2>'%s.err'", obj_path);
        k = run(cmd);
        remove(obj_path);
        sprintf(cmd, "%s.err", obj_path);
        if (k != 0) {
            /* the linker's words, unless what it found missing is a function ml took for C's: then where it is called */
            size_t elen = 0;
            u8 *err = os_read_file(cmd, &elen);
            const char *u = "undefined reference to `";
            char *p = err ? strstr((char *)err, u) : 0;
            remove(cmd);
            if (p) {
                char name[256], *q = p + strlen(u);
                size_t m = 0;
                while (*q && *q != '\'' && m < sizeof name - 1)
                    name[m++] = *q++;
                name[m] = 0;
                ml_undefined(name);
            }
            if (err)
                fwrite(err, 1, elen, stderr);
            fprintf(stderr, "ml: linking failed\n");
            return 1;
        }
        {
            size_t elen = 0;
            u8 *err = os_read_file(cmd, &elen);
            if (err)
                fwrite(err, 1, elen, stderr); /* (warnings) */
            remove(cmd);
        }
        if (run_it) {
            Buf c;
            memset(&c, 0, sizeof c);
#if defined(__x86_64__)
            if (opt_arch == ARCH_ARM64 && opt_target == TARGET_LINUX) { /* (aarch64 here: under qemu) */
                const char *q = os_exists("/usr/bin/qemu-aarch64-static") ? "qemu-aarch64-static " : "qemu-aarch64 ";
                buf_put(&c, q, strlen(q));
            }
#endif
            buf_put(&c, strchr(exe, '/') ? "'" : "'./", strchr(exe, '/') ? 1 : 3);
            buf_put(&c, exe, strlen(exe));
            buf_put(&c, "'", 1);
            for (i = argi; i < argc; i++) {
                buf_put(&c, " '", 2);
                buf_put(&c, argv[i], strlen(argv[i]));
                buf_put(&c, "'", 1);
            }
            buf_u8(&c, 0);
            fflush(stdout);
            k = run((char *)c.p);
            remove(exe);
            return k;
        }
    }
    return 0;
}
