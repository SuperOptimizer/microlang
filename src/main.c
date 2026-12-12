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
    0};

static void usage(void)
{
    fprintf(stderr, "usage: ml [-c | -r | --sx | --ex | --ir] [-o out] [--ptx file.ptx] [-O0|-O1|-O2] file.ml [args for -r]\n");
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
    pre = ml_read((const char *)b.p, b.len);
    text = os_read_file(in, &len);
    if (!text) {
        fprintf(stderr, "ml: cannot read %s\n", in);
        return 1;
    }
    src_name = in;
    top = ml_read((const char *)text, len);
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
    gpu = gen_program(all, o, dump_ir);
    if (dump_ir)
        return 0;
    memset(&b, 0, sizeof b);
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
        size_t n = strlen(mcc) * 2 + strlen(obj_path) * 2 + 160;
        char *exe = 0;
        if (run_it) {
            exe = (char *)xmalloc(strlen(obj_path) + 8);
            sprintf(exe, "%s.exe", obj_path);
        }
        cmd = (char *)xmalloc(n + (exe ? strlen(exe) : strlen(out)));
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
            sprintf(cmd, "'%s' '%s' -o '%s' -lm", mcc, obj_path, exe ? exe : out);
        k = run(cmd);
        remove(obj_path);
        if (k != 0) {
            fprintf(stderr, "ml: linking failed\n");
            return 1;
        }
        if (run_it) {
            Buf c;
            memset(&c, 0, sizeof c);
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
