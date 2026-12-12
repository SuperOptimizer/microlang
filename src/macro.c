/* Macros: s-expression templates, expanded before the checker sees the program.

     mac sq x = x*x                    sq(a+1) is (* (+ a 1) (+ a 1))
     mac unless c body... = ? !c (do body)
                                       the rest of the arguments, spliced where 'body' stands in a list

   (mac name (params) template). Expansion is by substitution, as in C: an argument used twice is evaluated twice,
   and names in the template are the names where it is used, except those that end in '_' (t_), which are new at
   each expansion. A template that names a macro is expanded again. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ml.h"

typedef struct Mac {
    u32 name, np, file; /* (a macro is of its file, and of the files that use it) */
    u32 *pn;
    int rest; /* the last parameter takes the rest */
    Node *body;
    struct Mac *next;
} Mac;

static Mac *macs;
static u32 nexp, cur_exp; /* expansions made; the one being made */

static u32 cur_file; /* the file of the top-level form being expanded */

static int sees(u32 a, u32 b)
{
    return a == b || (ml_deps[a][b >> 3] >> (b & 7) & 1);
}

static Mac *mac_find(u32 name)
{
    Mac *m;
    for (m = macs; m; m = m->next)
        if (m->name == name && sees(cur_file, m->file))
            return m;
    return 0;
}

static Node *copy(Node *n)
{
    Node *c = node_new(n->k, n->line, n->col);
    u32 k;
    c->file = n->file;
    c->sym = n->sym;
    c->i = n->i;
    c->f = n->f;
    c->s = n->s;
    c->op = n->op;
    c->paren = n->paren;
    if (n->k == N_STR)
        c->n = n->n;
    for (k = 0; n->k == N_LIST && k < n->n; k++)
        node_add(c, copy(n->kid[k]));
    return c;
}

static int param_of(Mac *m, Node *n)
{
    u32 k;
    if (n->k != N_SYM)
        return -1;
    for (k = 0; k < m->np; k++)
        if (m->pn[k] == n->sym)
            return (int)k;
    return -1;
}

static Node *subst(Mac *m, Node *t, Node **args, u32 nargs)
{
    int p = param_of(m, t);
    u32 k;
    if (p >= 0 && m->rest && (u32)p == m->np - 1) { /* the rest, not in a list: (do rest...) */
        Node *d = node_list(t->line, t->col);
        node_add(d, node_sym("do", t->line, t->col));
        for (k = (u32)p; k < nargs; k++)
            node_add(d, copy(args[k]));
        return d;
    }
    if (p >= 0)
        return copy(args[p]);
    if (t->k == N_SYM && intern_len(t->sym) > 1 && intern_str(t->sym)[intern_len(t->sym) - 1] == '_') {
        /* t_: a name of this expansion's own */
        char buf[256];
        Node *c = copy(t);
        sprintf(buf, "%.200s_%lu", intern_str(t->sym), (unsigned long)cur_exp);
        c->sym = intern_cstr(buf);
        return c;
    }
    if (t->k != N_LIST)
        return copy(t);
    {
        Node *l = node_list(t->line, t->col);
        l->paren = t->paren;
        for (k = 0; k < t->n; k++) {
            int q = param_of(m, t->kid[k]);
            if (q >= 0 && m->rest && (u32)q == m->np - 1) {
                u32 j;
                for (j = (u32)q; j < nargs; j++)
                    node_add(l, copy(args[j]));
            } else
                node_add(l, subst(m, t->kid[k], args, nargs));
        }
        return l;
    }
}

static Node *expand(Node *n, u32 depth);

static Node *apply(Mac *m, Node *use, Node **args, u32 nargs, u32 depth)
{
    u32 fixed = m->rest ? m->np - 1 : m->np;
    if (nargs < fixed || (nargs > fixed && !m->rest))
        ml_error(use, "macro '%s' takes %s%lu argument%s, not %lu", intern_str(m->name), m->rest ? "at least " : "",
                 (unsigned long)fixed, fixed == 1 ? "" : "s", (unsigned long)nargs);
    if (depth > 200 || ++nexp > 1000000)
        ml_error(use, "macro '%s' expands without end", intern_str(m->name));
    cur_exp = nexp;
    return expand(subst(m, m->body, args, nargs), depth + 1);
}

static const char *head(Node *n)
{
    return n->k == N_LIST && n->n && n->kid[0]->k == N_SYM ? intern_str(n->kid[0]->sym) : 0;
}

static Node *expand(Node *n, u32 depth)
{
    const char *h = head(n);
    Mac *m;
    u32 k, from = 0;
    if (n->k == N_SYM && !n->op && (m = mac_find(n->sym)) != 0 && m->np == 0)
        return apply(m, n, 0, 0, depth);
    if (n->k != N_LIST)
        return n;
    if (h && (m = mac_find(n->kid[0]->sym)) != 0)
        return apply(m, n, n->kid + 1, n->n - 1, depth);
    /* not into names, parameters, types and fields */
    if (h && (strcmp(h, "rec") == 0 || strcmp(h, "ext") == 0))
        return n;
    if (h && strcmp(h, "gpu") == 0)
        from = 3;
    else if (h && strcmp(h, "fn") == 0)
        from = n->n > 1 && n->kid[1]->k == N_LIST ? 2 : 3; /* (a lambda has no name) */
    else if (h && (strcmp(h, ":") == 0 || strcmp(h, ".") == 0)) {
        n->kid[1] = expand(n->kid[1], depth);
        return n;
    }
    for (k = from; k < n->n; k++)
        n->kid[k] = expand(n->kid[k], depth);
    return n;
}

Node *ml_expand(Node *top)
{
    Node *out = node_list(top->line, top->col);
    u32 k, j;
    for (k = 0; k < top->n; k++) {
        Node *n = top->kid[k];
        Mac *m;
        if (!(head(n) && strcmp(head(n), "mac") == 0))
            continue;
        if (n->n != 4 || n->kid[1]->k != N_SYM || n->kid[2]->k != N_LIST)
            ml_error(n, "mac name params = template");
        cur_file = n->file;
        if (mac_find(n->kid[1]->sym) && mac_find(n->kid[1]->sym)->file == n->file)
            ml_error(n->kid[1], "'%s' is defined twice", intern_str(n->kid[1]->sym));
        for (j = 0; j < top->n; j++)
            if (head(top->kid[j]) && strcmp(head(top->kid[j]), "fn") == 0 && top->kid[j]->n > 1 && top->kid[j]->file == n->file &&
                (top->kid[j]->kid[1]->k == N_SYM ? top->kid[j]->kid[1]->sym
                                                 : top->kid[j]->kid[1]->n == 3 ? top->kid[j]->kid[1]->kid[1]->sym : 0) == n->kid[1]->sym)
                ml_error(n->kid[1], "'%s' is a macro and a function", intern_str(n->kid[1]->sym));
        m = (Mac *)xmalloc(sizeof(Mac));
        memset(m, 0, sizeof *m);
        m->name = n->kid[1]->sym;
        m->file = n->file;
        m->body = n->kid[3];
        m->pn = (u32 *)xmalloc((n->kid[2]->n + 1) * sizeof(u32));
        for (j = 0; j < n->kid[2]->n; j++) {
            Node *p = n->kid[2]->kid[j];
            if (head(p) && strcmp(head(p), "...") == 0 && p->n == 2 && p->kid[1]->k == N_SYM && j + 1 == n->kid[2]->n) {
                m->rest = 1;
                p = p->kid[1];
            }
            if (p->k != N_SYM)
                ml_error(p, "a macro's parameter is a name (the last may be name...)");
            m->pn[m->np++] = p->sym;
        }
        m->next = macs;
        macs = m;
    }
    for (k = 0; k < top->n; k++)
        if (!(head(top->kid[k]) && strcmp(head(top->kid[k]), "mac") == 0)) {
            cur_file = top->kid[k]->file;
            node_add(out, expand(top->kid[k], 0));
        }
    return out;
}
