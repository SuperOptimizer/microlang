/* Nodes, diagnostics, and the canonical s-expression form (ml --sx), which the reader reads back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ml.h"

const char *src_name = "-";
const char *ml_files[256];
u32 ml_nfiles, ml_cur_file;
u8 ml_deps[256][32];

Node *node_new(int k, u32 line, u32 col)
{
    Node *n = (Node *)xmalloc(sizeof(Node));
    memset(n, 0, sizeof *n);
    n->k = (u8)k;
    n->line = line;
    n->col = col;
    n->file = (u16)ml_cur_file;
    return n;
}

Node *node_list(u32 line, u32 col)
{
    return node_new(N_LIST, line, col);
}

void node_add(Node *l, Node *k)
{
    if ((l->n & (l->n - 1)) == 0) /* 0, 1, 2, 4, ...: grow at each power of two */
        l->kid = (Node **)xrealloc(l->kid, (l->n ? l->n * 2 : 1) * sizeof(Node *));
    l->kid[l->n++] = k;
}

Node *node_sym(const char *name, u32 line, u32 col)
{
    Node *n = node_new(N_SYM, line, col);
    n->sym = intern_cstr(name);
    return n;
}

Node *node_copy(Node *n)
{
    Node *c = node_new(n->k, n->line, n->col);
    u32 k;
    c->file = n->file;
    c->sym = n->sym;
    c->f = n->f;
    c->s = n->s;
    c->paren = n->paren;
    if (n->k == N_INT)
        c->i = n->i;
    if (n->k == N_SYM)
        c->op = n->op;
    if (n->k == N_STR)
        c->n = n->n;
    for (k = 0; n->k == N_LIST && k < n->n; k++)
        node_add(c, node_copy(n->kid[k]));
    return c;
}

int is_sym(Node *n, const char *name)
{
    return n && n->k == N_SYM && strcmp(intern_str(n->sym), name) == 0;
}

void ml_error_lc(u32 line, u32 col, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "%s:%lu:%lu: error: ", src_name, (unsigned long)line, (unsigned long)col);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    if (ml_error_more)
        ml_error_more();
    exit(1);
}

void (*ml_error_more)(void);

void ml_error(Node *at, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "%s:%lu:%lu: error: ", at && ml_files[at->file] ? ml_files[at->file] : src_name,
            at ? (unsigned long)at->line : 0UL, at ? (unsigned long)at->col : 0UL);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    if (ml_error_more)
        ml_error_more();
    exit(1);
}

static void put(Buf *b, const char *s)
{
    buf_put(b, s, strlen(s));
}

void sx_print(Node *n, Buf *b)
{
    char tmp[64];
    u32 k;
    switch (n->k) {
    case N_SYM:
        put(b, intern_str(n->sym));
        break;
    case N_INT:
        sprintf(tmp, "%ld", (long)n->i);
        put(b, tmp);
        break;
    case N_FLT:
        sprintf(tmp, "%.17g", n->f);
        if (!strpbrk(tmp, ".einn"))
            strcat(tmp, ".0");
        put(b, tmp);
        break;
    case N_STR:
        buf_u8(b, '"');
        for (k = 0; k < n->n; k++) {
            int c = (u8)n->s[k];
            if (c == '\n')
                put(b, "\\n");
            else if (c == '\t')
                put(b, "\\t");
            else if (c == '"' || c == '\\') {
                buf_u8(b, '\\');
                buf_u8(b, (u32)c);
            } else if (c < 32 || c > 126) {
                sprintf(tmp, "\\x%02x", c);
                put(b, tmp);
            } else
                buf_u8(b, (u32)c);
        }
        buf_u8(b, '"');
        break;
    case N_LIST:
        buf_u8(b, '(');
        for (k = 0; k < n->n; k++) {
            if (k)
                buf_u8(b, ' ');
            sx_print(n->kid[k], b);
        }
        buf_u8(b, ')');
        break;
    }
}
