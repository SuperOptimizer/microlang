/* microlang (ml): one small language whose surface reads like Python and whose core is s-expressions.
   The reader turns the surface into nodes (lists, symbols, numbers, strings); the checker gives every node a type;
   the generator writes mcc's SSA IR, which mcc optimises and compiles to machine code. Strict C89. */
#ifndef ML_H
#define ML_H

#include "mcc.h"
#include "ir.h"

struct Node;
/* ---- types ---- */
enum { K_VOID, K_INT, K_UINT, K_FLT, K_PTR, K_ARR, K_REC, K_FN /* a function's address: b its result, fty its parameters */ };
typedef struct Ty {
    u8 k;
    u8 sz;           /* bytes of a scalar (pointers 8); of an array: its element's */
    u32 n;           /* K_ARR: element count */
    struct Ty *b;    /* K_PTR, K_ARR: what it points to / holds */
    struct Ty *next; /* (the table of pointer and array types; of records) */
    /* K_REC */
    u32 name, nf;
    u32 *fname;
    struct Ty **fty;
    u64 *foff, size;
    u32 align;
    u8 done; /* its fields are known */
    u8 slice; /* a slice []T: the record {p:*T n:i64}, b is T */
    u8 lam;   /* a lambda's own type: the record {e:*u8}, the addresses of what it captured; lamfn its template */
    struct Fn *lamfn;
    u8 map;   /* a map [K]V: the record {p:*E n:i64 c:i64}, n entries in c places (a power of two, or 0); b is E, the
                 record {h:u64 k:K v:V}, h 0 in a free place */
} Ty;
extern Ty *t_void, *t_i8, *t_i16, *t_i32, *t_i64, *t_u8, *t_u16, *t_u32, *t_u64, *t_f32, *t_f64;
Ty *ty_ptr(Ty *b);
Ty *ty_arr(Ty *b, u32 n);
Ty *ty_fn(Ty *ret, Ty **params, u32 n);
Ty *ty_slice(Ty *b);
Ty *ty_map(Ty *k, Ty *v);
int ml_asm_reg(const char *s);
Ty *ty_lam(struct Fn *tf);
Ty *node_aty(struct Node *n); /* a node's type, an array's own where the checker gave its first element's address */
u64 ty_size(Ty *t);
u32 ty_align(Ty *t);
int ty_field(Ty *r, u32 name); /* the index of a field of a record, or -1 */
Ty *rec_find(u32 name);
int ty_isnum(Ty *t); /* integer or float */
int ty_isint(Ty *t); /* K_INT or K_UINT */
void ty_str(Ty *t, Buf *b);
int is_type(struct Node *n);
int is_type(struct Node *n); /* n is written as a type */
Ty *ml_type(struct Node *n); /* a type as written: i32, (* u8), ([] 10 f) */
Ty *ty_unify(Ty *a, int la, Ty *b, int lb); /* where two values meet; la, lb: untyped numbers */

/* ---- nodes ---- */
enum { N_SYM, N_INT, N_FLT, N_STR, N_LIST };
typedef struct Var Var;
typedef struct Fn Fn;
typedef struct Node {
    u8 k;
    u8 lit;  /* checker: a literal (or arithmetic of literals) whose type gives way to the other operand's */
    u8 op;   /* reader: a symbol that stood alone as an operator */
    u8 paren; /* reader: a list written in parentheses, ((f x)) is a list of one */
    u16 file; /* which of ml_files it was read from */
    u32 line, col;
    u32 sym; /* N_SYM: interned name */
    u64 i;   /* N_INT; N_SYM in a kernel: 1 + which of tx ty tz bx .. iz it is */
    double f; /* N_FLT */
    char *s;  /* N_STR: bytes, NUL terminated; n is their count */
    u32 n;    /* N_LIST: number of kids; N_STR: length */
    struct Node **kid;
    Ty *ty;   /* checker */
    Var *var; /* checker: the variable a symbol (or a declaration) names */
    Fn *fn;   /* checker: the function a call calls */
} Node;

Node *node_new(int k, u32 line, u32 col);
Node *node_list(u32 line, u32 col);
void node_add(Node *l, Node *k);
Node *node_sym(const char *name, u32 line, u32 col);
Node *node_copy(Node *n); /* as the reader made it: nothing the checker added */
int is_sym(Node *n, const char *name);
extern const char *src_name;
extern const char *ml_files[256]; /* the files read: the program's, and what it uses */
extern u32 ml_nfiles, ml_cur_file;
extern u8 ml_deps[256][32]; /* ml_deps[a] has bit b: file a uses file b (or uses what uses it): it sees b's globals */
void ml_error(Node *at, const char *fmt, ...);
extern void (*ml_error_more)(void); /* the checker: where the function the error is in was called from */
void ml_error_lc(u32 line, u32 col, const char *fmt, ...);
void ml_undefined(const char *name); /* check.c: linking found no name: the error at its call, if it was one */

/* read.c: the surface syntax to nodes. Returns the top-level forms in a list. */
Node *ml_read(const char *text, size_t len);
/* macro.c: the program without its macros, each use of one replaced by what it stands for */
Node *ml_expand(Node *top);
/* sx.c: a node as an s-expression */
void sx_print(Node *n, Buf *b);

/* ---- checker ---- */
struct Var {
    u32 name;
    Ty *ty;
    u8 global, param;
    u8 made;   /* generator: a global's storage is made */
    u8 cap;    /* a lambda's: a variable of the function around it, reached through the closure's env (capi) */
    u32 capi;
    Var *capof;
    u8 shared; /* sh x:T in a kernel: one for the block, in the device's shared memory (global, by its symbol) */
    u8 each;   /* made by @ x s: another @ may make x again, of another type */
    u8 zero;   /* cleared where the function begins (a map made by its first d[k] = v) */
    u8 boxed;  /* captured by a lambda that outlives its function: kept in the heap, the slot holds its address */
    u16 file;  /* global: the file that defines it (a function of another file assigning the name makes a local) */
    u32 sym;  /* global: object symbol */
    u32 slot; /* local: stack slot (generator) */
    Var *next;
};
struct Fn {
    u32 name;
    u16 file;    /* the file that defines it */
    u8 shared;   /* another file defines a function of its name too: its symbol is name.file */
    Ty *ret;     /* 0 until known */
    u8 state;    /* 0 not checked, 1 being checked, 2 checked */
    u8 ext;      /* defined elsewhere (C) */
    u8 variadic;
    u8 ret_said; /* the return type was written */
    u32 nparams;
    u32 *pname;
    Ty **pty;
    Node *def;   /* (fn ...) */
    Var *vars;   /* its locals and parameters */
    Ty *rets;    /* the types its returns gave, joined */
    u8 has_ret;
    u8 lambda;   /* written in place: (fn (params) body) */
    u8 guessed;  /* a call was given i64 while what it returns was still being worked out */
    u8 kernel;   /* gpu name params = body: device code, launched with go */
    u64 untyped; /* parameters written without a type: the function is generic, one copy for each set of their types */
    u8 used;     /* generic: the copy that is the function itself (its untyped parameters i64) is called or taken */
    Fn *inst;    /* generic: its other copies */
    Fn *inst_next;
    Fn *outer;   /* a lambda: the function it was written in */
    u32 ncap;    /* a lambda's copy: how many variables around it it uses (it is given the env when not 0) */
    Fn *of;      /* a copy of a generic function or lambda: the one it was made from */
    Var **capv;  /* a lambda (the one written): the variables around it its copies use, in the order of its env */
    u32 ncapv;
    u8 esc;      /* a lambda (the one written) that outlives the function it is made in: its env is malloc'd */
    u8 sym_done; /* generator: its code is made, or being made */
    u32 sym;     /* object symbol */
    Node *made_at; /* a copy of a generic function or lambda: the call it was made for */
    Node *call1; /* a C function not declared: its first call (where linking's 'undefined' is reported) */
    Fn *next;
};
extern Fn *fns;
extern Var *globals;
void check_program(Node *top);
Fn *fn_find(u32 name);

/* gen.c */
int gen_program(Node *top, Obj *o, int dump_ir); /* whether there are kernels (the program then links the CUDA run time) */

#endif
