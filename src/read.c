/* The reader: microlang's surface syntax to s-expression nodes.

   A line is a list:              f a b           (f a b)
   Lines indented under it are    f a             (f a (g x) y)
   more elements of it:             g x
                                    y
   A line of one element is that element; a line ending in ':' gathers its indented lines into one element (do ...),
   a line beginning with ':' adds to the list the line before it filled (else, elif), and ':' inside a line makes the
   rest of the line one element. Spaces separate elements; operators written without spaces bind tighter than spaces:
   'f n-1 x*2' is (f (- n 1) (* x 2)). An operator standing alone between elements is infix ('x = a + b' is
   (= x (+ a b))), at the head of a list prefix ('+ a b'). 'f(a b)' is (f a b), 'a[i]' ([] a i), 'p.x' (. p x),
   'e:T' (: e T). Parenthesised s-expressions are read as they are, so the canonical form (ml --sx) reads back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ml.h"

static const char *p, *end, *lstart; /* cursor, end of text, start of the current physical line */
static u32 lno;

#define COL() ((u32)(p - lstart) + 1)

static void rerr(const char *msg)
{
    ml_error_lc(lno, COL(), "%s", msg);
}

static void newline(void)
{
    p++;
    lno++;
    lstart = p;
}

/* white space within a line, comments to the end of it; inside brackets, newlines too (depth > 0). Commas are spaces. */
static void skip_ws(int depth)
{
    for (;;) {
        if (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == ','))
            p++;
        else if (p < end && *p == '#')
            while (p < end && *p != '\n')
                p++;
        else if (p < end && *p == '\n' && depth > 0)
            newline();
        else if (p < end && *p == '\\' && p + 1 < end && p[1] == '\n') {
            p++; /* a backslash at the end of a line joins the next one to it */
            newline();
        } else
            break;
    }
}

static int at_end_of_item(void)
{
    return p >= end || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '#' || *p == ')' || *p == ']' ||
           *p == ',';
}

/* ---- operators ---- */

typedef struct Op {
    const char *s;
    int prec;  /* as an infix operator; 0: prefix only */
    int right; /* right associative */
} Op;
static const Op ops[] = {
    {"<<=", 1, 1}, {">>=", 1, 1}, {"...", 0, 0},
    {"..", 6, 0}, {"==", 4, 0}, {"!=", 4, 0}, {"<=", 4, 0}, {">=", 4, 0}, {"&&", 3, 0}, {"||", 2, 0},
    {"<<", 10, 0}, {">>", 10, 0}, {"+=", 1, 1}, {"-=", 1, 1}, {"**", 13, 1}, {"*=", 1, 1}, {"/=", 1, 1}, {"%=", 1, 1},
    {"&=", 1, 1}, {"|=", 1, 1}, {"^=", 1, 1},
    {"=", 1, 1}, {"<", 4, 0}, {">", 4, 0}, {"+", 11, 0}, {"-", 11, 0}, {"*", 12, 0}, {"/", 12, 0}, {"%", 12, 0},
    {"&", 9, 0}, {"|", 7, 0}, {"^", 8, 0}, {"!", 0, 0}, {"~", 0, 0},
    {0, 0, 0}};

static const Op *match_op(const char *q)
{
    const Op *o;
    for (o = ops; o->s; o++) {
        size_t n = strlen(o->s);
        if ((size_t)(end - q) >= n && memcmp(q, o->s, n) == 0)
            return o;
    }
    return 0;
}

static const Op *op_named(u32 sym)
{
    const Op *o;
    for (o = ops; o->s; o++)
        if (strcmp(o->s, intern_str(sym)) == 0)
            return o;
    return 0;
}

static Node *list2(const char *head, Node *a, Node *b, u32 line, u32 col)
{
    Node *l = node_list(line, col);
    node_add(l, node_sym(head, line, col));
    node_add(l, a);
    if (b)
        node_add(l, b);
    return l;
}

/* ---- terms: what is written without spaces ---- */

static Node *items_to_node(Node **it, u32 n, Node **kids, u32 nkids, int unwrap, Node **tail);
struct Items;
static void chains(Node **it, u32 n, struct Items *out);
static Node *read_group(int close, u32 line, u32 col, int args);
static Node *term(void);
static Node *binary(int minp);

static int idstart(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int idchar(int c)
{
    return idstart(c) || (c >= '0' && c <= '9');
}

static Node *read_ident(void)
{
    const char *s = p;
    Node *n = node_new(N_SYM, lno, COL());
    while (p < end && idchar((u8)*p))
        p++;
    n->sym = intern(s, (size_t)(p - s));
    return n;
}

static int hexval(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static int read_escape(void)
{
    int c = (u8)*p++;
    if (c != '\\')
        return c;
    if (p >= end)
        rerr("unfinished escape");
    c = (u8)*p++;
    switch (c) {
    case 'n': return '\n';
    case 't': return '\t';
    case 'r': return '\r';
    case '0': return 0;
    case 'e': return 27;
    case 'x': {
        int v = 0, k;
        for (k = 0; k < 2 && p < end && hexval((u8)*p) >= 0; k++)
            v = v * 16 + hexval((u8)*p++);
        return v;
    }
    default: return c;
    }
}

static Node *read_number(void)
{
    Node *n = node_new(N_INT, lno, COL());
    const char *s = p;
    u64 v = 0;
    if (*p == '0' && p + 1 < end && (p[1] == 'x' || p[1] == 'b')) {
        int base = p[1] == 'x' ? 16 : 2;
        p += 2;
        while (p < end && (hexval((u8)*p) >= 0 || *p == '_') && (base == 16 || *p == '0' || *p == '1' || *p == '_')) {
            if (*p != '_')
                v = v * (u64)base + (u64)hexval((u8)*p);
            p++;
        }
        n->i = v;
        return n;
    }
    while (p < end && ((*p >= '0' && *p <= '9') || *p == '_'))
        p++;
    /* a fraction needs a digit after the point: 0..n is a range */
    if ((p + 1 < end && *p == '.' && p[1] >= '0' && p[1] <= '9') || (p < end && (*p == 'e' || *p == 'E') && p + 1 < end &&
                                                                     ((p[1] >= '0' && p[1] <= '9') || p[1] == '-' || p[1] == '+'))) {
        char buf[128];
        size_t k = 0;
        if (*p == '.') {
            p++;
            while (p < end && *p >= '0' && *p <= '9')
                p++;
        }
        if (p < end && (*p == 'e' || *p == 'E')) {
            p++;
            if (*p == '-' || *p == '+')
                p++;
            while (p < end && *p >= '0' && *p <= '9')
                p++;
        }
        for (; s < p && k + 1 < sizeof buf; s++)
            if (*s != '_')
                buf[k++] = *s;
        buf[k] = 0;
        n->k = N_FLT;
        n->f = strtod(buf, 0);
        return n;
    }
    for (; s < p; s++)
        if (*s != '_')
            v = v * 10 + (u64)(*s - '0');
    n->i = v;
    return n;
}

static Node *read_string(void)
{
    Node *n = node_new(N_STR, lno, COL());
    Buf b;
    memset(&b, 0, sizeof b);
    p++;
    while (p < end && *p != '"') {
        if (*p == '\n')
            rerr("newline in a string");
        buf_u8(&b, (u32)read_escape());
    }
    if (p >= end)
        rerr("unfinished string");
    p++;
    buf_u8(&b, 0);
    n->s = (char *)b.p;
    n->n = (u32)b.len - 1;
    return n;
}

/* a type, after ':' — i32, *u8, [10]f, **i */
static Node *read_type(void)
{
    u32 line = lno, col = COL();
    if (p < end && *p == '*') {
        p++;
        return list2("*", read_type(), 0, line, col);
    }
    if (p < end && *p == '[') {
        Node *n;
        p++;
        if (p < end && *p == ']') { /* []T: a slice */
            p++;
            return list2("[]", read_type(), 0, line, col);
        }
        if (p < end && (idstart((u8)*p) || *p == '*' || *p == '[')) { /* [K]V: a map */
            Node *k = read_type();
            if (p >= end || *p != ']')
                rerr("']' expected");
            p++;
            return list2("[]", k, read_type(), line, col);
        }
        if (p >= end || *p < '0' || *p > '9')
            rerr("an array type is [N]T, a slice's []T, a map's [K]V");
        n = read_number();
        if (p >= end || *p != ']')
            rerr("']' expected");
        p++;
        return list2("[]", n, read_type(), line, col);
    }
    if (p < end && idstart((u8)*p)) {
        Node *id = read_ident();
        if (is_sym(id, "fn") && p < end && *p == '(') { /* fn(i *u8)i: a function's type, (fn (i (* u8)) i) */
            Node *ps = node_list(line, col), *l = node_list(line, col);
            p++;
            for (;;) {
                while (p < end && (*p == ' ' || *p == ','))
                    p++;
                if (p < end && *p == ')')
                    break;
                node_add(ps, read_type());
            }
            p++;
            node_add(l, id);
            node_add(l, ps);
            node_add(l, p < end && (idstart((u8)*p) || *p == '*' || *p == '[') ? read_type() : node_sym("v", line, col));
            return l;
        }
        return id;
    }
    rerr("a type expected");
    return 0;
}

static Node *primary(void)
{
    u32 line = lno, col = COL();
    if (p >= end)
        rerr("unexpected end of file");
    if (*p >= '0' && *p <= '9')
        return read_number();
    if (idstart((u8)*p))
        return read_ident();
    if (*p == '"')
        return read_string();
    if (*p == '\'') {
        Node *n = node_new(N_INT, line, col);
        p++;
        n->i = (u64)read_escape();
        if (p >= end || *p != '\'')
            rerr("unfinished character");
        p++;
        return n;
    }
    if (*p == '(') {
        Node *g;
        p++;
        g = read_group(')', line, col, 0);
        if (g->k == N_LIST)
            g->paren = 1;
        return g;
    }
    if (*p == '[') {
        /* [4]f: a type, as sz takes; [a b c]: an array, (ar a b c) */
        const char *q = p + 1;
        Node *g, *l;
        u32 k;
        while (q < end && *q >= '0' && *q <= '9')
            q++;
        if (q > p + 1 && q + 1 < end && *q == ']' && (idstart((u8)q[1]) || q[1] == '*' || q[1] == '['))
            return read_type();
        p++;
        g = read_group(']', line, col, 1);
        if (!g->n)
            rerr("an array of nothing");
        l = node_list(line, col);
        node_add(l, node_sym("ar", line, col));
        for (k = 0; k < g->n; k++)
            node_add(l, g->kid[k]);
        return l;
    }
    rerr("an expression expected");
    return 0;
}

static Node *postfix(void)
{
    Node *n = primary();
    for (;;) {
        u32 line = lno, col = COL();
        if (p < end && *p == '(') { /* f(a b): a call */
            Node *g, *l = node_list(line, col);
            u32 k;
            p++;
            g = read_group(')', line, col, 1);
            node_add(l, n);
            for (k = 0; k < g->n; k++)
                node_add(l, g->kid[k]);
            n = l;
        } else if (p < end && *p == '[') {
            Node *g, *l = node_list(line, col);
            u32 k;
            p++;
            g = read_group(']', line, col, 1);
            node_add(l, node_sym("[]", line, col));
            node_add(l, n);
            for (k = 0; k < g->n; k++)
                node_add(l, g->kid[k]);
            n = l;
        } else if (n->k == N_SYM && p + 2 < end && p[0] == '.' && p[1] == '.' && p[2] == '.') {
            p += 3; /* name...: a macro's rest parameter */
            n = list2("...", n, 0, line, col);
        } else if (p + 1 < end && *p == '.' && idstart((u8)p[1])) {
            p++;
            n = list2(".", n, read_ident(), line, col);
        } else if (p + 1 < end && *p == ':' && (idstart((u8)p[1]) || p[1] == '*' || p[1] == '[')) {
            p++;
            n = list2(":", n, read_type(), line, col);
        } else
            return n;
    }
}

static Node *binary(int minp);

static Node *unary(void)
{
    u32 line = lno, col = COL();
    if (p + 2 < end && p[0] == '.' && p[1] == '.' && p[2] != ' ' && p[2] != ']') { /* ..hi: 0..hi */
        Node *z = node_new(N_INT, line, col);
        p += 2;
        return list2("..", z, binary(7), line, col);
    }
    if (p < end && (*p == '-' || *p == '!' || *p == '~' || *p == '*' || *p == '&') && p + 1 < end && !at_end_of_item() &&
        p[1] != ' ' && p[1] != '\t' && p[1] != '\n' && !(p[0] == '&' && p[1] == '&')) {
        char op[2];
        Node *x;
        op[0] = *p++;
        op[1] = 0;
        x = unary();
        if (op[0] == '-' && x->k == N_INT && !x->lit) {
            x->i = (u64)-(i64)x->i;
            return x;
        }
        if (op[0] == '-' && x->k == N_FLT) {
            x->f = -x->f;
            return x;
        }
        return list2(op, x, 0, line, col);
    }
    return postfix();
}

static Node *binary(int minp)
{
    Node *l = unary();
    for (;;) {
        u32 line = lno, col = COL();
        const Op *o = p < end ? match_op(p) : 0;
        Node *r;
        if (!o || o->prec == 0 || o->prec < minp)
            return l;
        p += strlen(o->s);
        if (strcmp(o->s, "..") == 0 && p < end && *p == ']') { /* a[lo..]: to the end */
            l = list2("..", l, 0, line, col);
            continue;
        }
        if (at_end_of_item())
            rerr("an operand expected after the operator");
        r = binary(o->right ? o->prec : o->prec + 1);
        l = list2(o->s, l, r, line, col);
    }
}

static Node *term(void)
{
    u32 line = lno, col = COL();
    if (*p == '^' && p + 1 < end && !(p[1] == ' ' || p[1] == '\t' || p[1] == '\n' || p[1] == '=')) {
        p++; /* ^e: return e, all of it */
        return list2("^", binary(1), 0, line, col);
    }
    return binary(1);
}

/* ---- elements ---- */

typedef struct Items {
    Node **v;
    u32 n, cap;
} Items;

static void items_add(Items *it, Node *n)
{
    if (it->n == it->cap) {
        it->cap = it->cap ? it->cap * 2 : 8;
        it->v = (Node **)xrealloc(it->v, it->cap * sizeof(Node *));
    }
    it->v[it->n++] = n;
}

enum { COLON_NONE, COLON_LEAD, COLON_TRAIL };

/* Reads the elements of a line (depth 0) or of a bracket (depth 1, up to 'close'). *colon: a ':' that began or ended
   the line. A ':' in the middle makes the rest one element. */
static void read_items(Items *it, int depth, int close, int *lead, int *trail)
{
    *lead = *trail = 0;
    for (;;) {
        u32 line, col;
        skip_ws(depth);
        line = lno;
        col = COL();
        if (p >= end || (*p == '\n' && depth == 0))
            return;
        if (depth > 0 && *p == close)
            return;
        if (*p == ')' || *p == ']')
            rerr("unbalanced bracket");
        if (*p == ':' && (p + 1 >= end || p[1] == ' ' || p[1] == '\t' || p[1] == '\n' || p[1] == '\r' || p[1] == '#' ||
                          p[1] == close)) {
            p++;
            if (it->n == 0 && depth > 0) { /* (: e T) */
                items_add(it, node_sym(":", line, col));
                continue;
            }
            skip_ws(depth);
            if (it->n == 0 && depth == 0) {
                *lead = 1;
                continue;
            }
            if (p >= end || (*p == '\n' && depth == 0) || (depth > 0 && *p == close)) {
                *trail = 1;
                return;
            }
            {
                Items rest;
                int l2, t2;
                Node *tl;
                memset(&rest, 0, sizeof rest);
                read_items(&rest, depth, close, &l2, &t2);
                if (t2)
                    *trail = 1;
                items_add(it, items_to_node(rest.v, rest.n, 0, 0, 1, &tl));
                free(rest.v);
                return;
            }
        }
        if (*p == '\\' && p + 1 < end && p[1] != '\n') { /* \x y: body, a function of its own: (fn (x y) body) */
            Node *fn = node_list(line, col), *ps = node_list(line, col), *tl;
            Items rest;
            int l2, t2;
            p++;
            for (;;) {
                skip_ws(depth);
                if (p < end && *p == ':')
                    break;
                if (p >= end || *p == '\n' || (depth > 0 && *p == close))
                    rerr("\\params: body");
                node_add(ps, term());
            }
            p++;
            memset(&rest, 0, sizeof rest);
            read_items(&rest, depth, close, &l2, &t2);
            if (!rest.n)
                rerr("a lambda's body expected after ':'");
            node_add(fn, node_sym("fn", line, col));
            node_add(fn, ps);
            node_add(fn, items_to_node(rest.v, rest.n, 0, 0, 1, &tl));
            free(rest.v);
            items_add(it, fn);
            if (t2)
                *trail = 1;
            return;
        }
        if (*p == '?' || *p == '@') { /* always a symbol of their own: ?n<2 is ? n<2 */
            char s[2];
            s[0] = *p++;
            s[1] = 0;
            items_add(it, node_sym(s, line, col));
            continue;
        }
        if (*p == '[' && p + 1 < end && p[1] == ']') {
            if (p + 2 < end && (idstart((u8)p[2]) || p[2] == '*' || p[2] == '[')) { /* []T: a type (mk []T n) */
                items_add(it, read_type());
                if (!at_end_of_item() && !(p < end && *p == ':'))
                    rerr("unexpected character");
                continue;
            }
            p += 2;
            items_add(it, node_sym("[]", line, col));
            continue;
        }
        if (*p == '.' && (p + 1 >= end || p[1] != '.') && (p + 1 >= end || p[1] == ' ' || p[1] == '\t')) {
            p++;
            items_add(it, node_sym(".", line, col));
            continue;
        }
        {
            const Op *o = match_op(p);
            if (o) {
                const char *q = p + strlen(o->s);
                if (q >= end || *q == ' ' || *q == '\t' || *q == '\n' || *q == '\r' || *q == ')' || *q == ']' || *q == '#') {
                    Node *s = node_sym(o->s, line, col);
                    s->op = (u8)(strcmp(o->s, "...") != 0);
                    p = q;
                    items_add(it, s);
                    continue;
                }
            }
        }
        items_add(it, term());
        if (!at_end_of_item() && !(p < end && *p == ':'))
            rerr("unexpected character");
    }
}

/* The elements up to ')' or ']'. args: as the arguments of a call or an index, in a list (f(a b), f(a + b), f()); else
   as a parenthesised expression: (f) and (f a) are lists, (a+b) and (5) what they hold, (a + b) infix. */
static Node *read_group(int close, u32 line, u32 col, int args)
{
    Items it;
    int lead, trail;
    Node *n, *tl;
    u32 k;
    memset(&it, 0, sizeof it);
    read_items(&it, 1, close, &lead, &trail);
    if (p >= end || *p != close)
        ml_error_lc(line, col, "unclosed '%c'", close == ')' ? '(' : '[');
    p++;
    if (args && it.n > 1 && is_sym(it.v[0], "?")) { /* f(? c a b): one argument, the conditional */
        n = node_list(line, col);
        node_add(n, items_to_node(it.v, it.n, 0, 0, 1, &tl));
    } else if (args) {
        Items a;
        memset(&a, 0, sizeof a);
        chains(it.v, it.n, &a);
        n = node_list(line, col);
        for (k = 0; k < a.n; k++)
            node_add(n, a.v[k]);
        free(a.v);
    } else if (it.n == 1 && it.v[0]->k == N_SYM) {
        n = node_list(line, col);
        node_add(n, it.v[0]);
    } else if (it.n == 1 && !(it.v[0]->k == N_LIST && it.v[0]->paren)) {
        n = it.v[0];
    } else if (it.n == 1) {
        n = node_list(line, col);
        node_add(n, it.v[0]);
    } else {
        n = items_to_node(it.v, it.n, 0, 0, 1, &tl); /* (a + b) is (+ a b); (f a) stays a list */
        n->line = line;
        n->col = col;
    }
    free(it.v);
    return n;
}

/* ---- lines to nodes ---- */


static int is_binop(Node *n)
{
    const Op *o;
    return n->k == N_SYM && n->op && (o = op_named(n->sym)) != 0 && o->prec > 0;
}

static int is_op_item(Node *n)
{
    return n->k == N_SYM && n->op;
}

static Node *list3(Node *op, Node *a, Node *b)
{
    Node *l = node_list(op->line, op->col);
    node_add(l, op);
    node_add(l, a);
    if (b)
        node_add(l, b);
    return l;
}

/* Groups each chain 'x op y op z' of it[0..n) into one element, by precedence; an operator right after another (or
   first in a chain) is a prefix one. Appends the elements to out. */
static void chains(Node **it, u32 n, Items *out)
{
    Node **vstk = (Node **)xmalloc((n + 1) * sizeof(Node *)), **ostk = (Node **)xmalloc((n + 1) * sizeof(Node *));
    u32 i = 0;
    while (i < n) {
        u32 nv = 0, no = 0;
        for (;;) {
            /* an operand: prefix operators, then an element */
            Node *pre[16], *x;
            u32 npre = 0;
            while (i < n && is_op_item(it[i]) && !(i + 1 == n && is_sym(it[i], "^"))) { /* (^ last: a bare return) */
                if (npre == 16)
                    ml_error(it[i], "too many prefix operators");
                pre[npre++] = it[i++];
            }
            if (i >= n)
                ml_error(it[n - 1], "an operand expected after '%s'", intern_str(it[n - 1]->sym));
            x = it[i++];
            while (npre)
                x = list3(pre[--npre], x, 0);
            vstk[nv++] = x;
            if (i + 1 < n && is_binop(it[i])) {
                const Op *o = op_named(it[i]->sym);
                while (no) {
                    const Op *t = op_named(ostk[no - 1]->sym);
                    if (!(t->prec > o->prec || (t->prec == o->prec && !o->right)))
                        break;
                    vstk[nv - 2] = list3(ostk[--no], vstk[nv - 2], vstk[nv - 1]);
                    nv--;
                }
                ostk[no++] = it[i++];
                continue;
            }
            if (i < n && is_op_item(it[i]) && !(i + 1 == n && is_sym(it[i], "^")))
                ml_error(it[i], i + 1 < n ? "'%s' is not an infix operator" : "an operand expected after '%s'",
                         intern_str(it[i]->sym));
            break;
        }
        while (no) {
            vstk[nv - 2] = list3(ostk[--no], vstk[nv - 2], vstk[nv - 1]);
            nv--;
        }
        items_add(out, vstk[0]);
    }
    free(vstk);
    free(ostk);
}

/* Elements it[0..n) as one node, kids appended to its list. An assignment operator standing alone splits the whole
   ('x = f a b' is (= x (f a b))); other operators join the elements beside them ('f a + 1' is (f (+ a 1))); an
   operator first is the head of a prefix form ('+ a b'). unwrap: a single element is itself, not a list of one. */
static Node *items_to_node(Node **it, u32 n, Node **kids, u32 nkids, int unwrap, Node **tail)
{
    Items out;
    Node *l;
    u32 k, start = 0;
    *tail = 0;
    if (n && !is_op_item(it[0]))
        for (k = 1; k < n; k++)
            if (is_op_item(it[k]) && op_named(it[k]->sym) && op_named(it[k]->sym)->prec == 1) {
                Node *t1, *lhs, *rhs;
                if (k + 1 >= n && !nkids)
                    ml_error(it[k], "a value expected after '%s'", intern_str(it[k]->sym));
                lhs = items_to_node(it, k, 0, 0, 1, &t1);
                rhs = items_to_node(it + k + 1, n - k - 1, kids, nkids, 1, tail);
                return list3(it[k], lhs, rhs);
            }
    memset(&out, 0, sizeof out);
    if (n && is_op_item(it[0])) {
        items_add(&out, it[0]);
        start = 1;
    }
    chains(it + start, n - start, &out);
    if (out.n == 1 && nkids == 0 && unwrap && !(start && 0)) {
        l = out.v[0];
        free(out.v);
        *tail = l->k == N_LIST ? l : 0;
        return l;
    }
    l = node_list(n ? it[0]->line : lno, n ? it[0]->col : 1);
    for (k = 0; k < out.n; k++)
        node_add(l, out.v[k]);
    for (k = 0; k < nkids; k++)
        node_add(l, kids[k]);
    free(out.v);
    *tail = l;
    return l;
}

typedef struct Line {
    Items it;
    u32 indent, line, col;
    int lead, trail;
    struct Line **kid;
    u32 nkid, capkid;
} Line;

static int const_expr(Node *n)
{
    u32 k;
    if (n->k == N_INT || n->k == N_FLT || n->k == N_STR)
        return 1;
    if (n->k != N_LIST || n->n < 2 || n->kid[0]->k != N_SYM)
        return 0;
    if (is_sym(n->kid[0], ":"))
        return const_expr(n->kid[1]);
    if (!op_named(n->kid[0]->sym) || is_sym(n->kid[0], "=") || is_sym(n->kid[0], ".."))
        return 0;
    for (k = 1; k < n->n; k++)
        if (!const_expr(n->kid[k]))
            return 0;
    return 1;
}

static Node *convert(Line *L, int top, Node **tail);

/* the kids of a line; those that begin with ':' add to the list the one before them filled */
static void convert_kids(Line *L, Items *out)
{
    u32 k;
    Node *prev = 0;
    for (k = 0; k < L->nkid; k++) {
        Line *c = L->kid[k];
        if (c->lead) {
            Node *tl, *e;
            Items sub;
            if (!prev)
                ml_error_lc(c->line, c->col, "':' continues nothing");
            if (c->it.n) {
                e = items_to_node(c->it.v, c->it.n, 0, 0, 1, &tl);
                node_add(prev, e);
            }
            memset(&sub, 0, sizeof sub);
            convert_kids(c, &sub);
            if (sub.n == 1) {
                node_add(prev, sub.v[0]);
            } else if (sub.n > 1) {
                Node *d = node_list(c->line, c->col);
                u32 j;
                node_add(d, node_sym("do", c->line, c->col));
                for (j = 0; j < sub.n; j++)
                    node_add(d, sub.v[j]);
                node_add(prev, d);
            }
            free(sub.v);
            continue;
        }
        items_add(out, convert(c, 0, &prev));
    }
}

static Node *convert(Line *L, int top, Node **tail)
{
    Items kids;
    Node **kv;
    u32 nk, k;
    memset(&kids, 0, sizeof kids);
    convert_kids(L, &kids);
    kv = kids.v;
    nk = kids.n;
    if (L->trail && nk > 1) { /* f x: + lines: one element (do ...) */
        Node *d = node_list(L->line, L->col);
        node_add(d, node_sym("do", L->line, L->col));
        for (k = 0; k < nk; k++)
            node_add(d, kv[k]);
        kv[0] = d;
        nk = 1;
    }
    if (top) {
        /* name params... = body: a function; name = constant: a global */
        for (k = 1; k < L->it.n && !(L->it.v[0]->k == N_SYM && L->it.v[0]->op); k++)
            if (is_sym(L->it.v[k], "=") && L->it.v[k]->op)
                break;
        if (k < L->it.n && !(L->it.v[0]->k == N_SYM && L->it.v[0]->op)) {
            u32 eq = k, j;
            Node *tl, *rhs = 0, *fn, *params;
            if (eq + 1 < L->it.n || nk)
                rhs = eq + 1 < L->it.n ? items_to_node(L->it.v + eq + 1, L->it.n - eq - 1, kv, nk, 1, &tl) : 0;
            if (is_sym(L->it.v[0], "mac")) { /* mac name params = template */
                if (eq < 2)
                    ml_error(L->it.v[0], "mac name params = template");
                fn = node_list(L->line, L->col);
                node_add(fn, L->it.v[0]);
                node_add(fn, L->it.v[1]);
                params = node_list(L->line, L->col);
                for (j = 2; j < eq; j++)
                    node_add(params, L->it.v[j]);
                node_add(fn, params);
                if (rhs)
                    node_add(fn, rhs);
                else if (nk == 1)
                    node_add(fn, kv[0]);
                else {
                    Node *d = node_list(L->line, L->col);
                    node_add(d, node_sym("do", L->line, L->col));
                    for (j = 0; j < nk; j++)
                        node_add(d, kv[j]);
                    node_add(fn, d);
                }
                free(kids.v);
                *tail = 0;
                return fn;
            }
            if (eq == 1 && L->it.v[0]->k == N_LIST && L->it.v[0]->n == 1 && !L->it.v[0]->paren && L->it.v[0]->kid[0]->k == N_SYM &&
                (rhs || nk)) { /* name() = expr: a function of no parameters, also in a script */
                fn = node_list(L->line, L->col);
                node_add(fn, node_sym("fn", L->line, L->col));
                node_add(fn, L->it.v[0]->kid[0]);
                node_add(fn, node_list(L->line, L->col));
                if (rhs)
                    node_add(fn, rhs);
                else
                    for (j = 0; j < nk; j++)
                        node_add(fn, kv[j]);
                free(kids.v);
                *tail = 0;
                return fn;
            }
            if (eq > 1 || !rhs || !const_expr(rhs)) {
                /* gpu name params = body: a kernel, (gpu name (params) body...) */
                u32 g = is_sym(L->it.v[0], "gpu") && eq >= 2;
                fn = node_list(L->line, L->col);
                node_add(fn, node_sym(g ? "gpu" : "fn", L->line, L->col));
                node_add(fn, L->it.v[g]);
                params = node_list(L->line, L->col);
                for (j = 1 + g; j < eq; j++)
                    node_add(params, L->it.v[j]);
                node_add(fn, params);
                if (rhs)
                    node_add(fn, rhs);
                else
                    for (j = 0; j < nk; j++)
                        node_add(fn, kv[j]);
                fn->op = (u8)(eq == 1 && rhs && !g); /* (name = expr: in a script, a statement; see main.c script) */
                free(kids.v);
                *tail = 0;
                return fn;
            }
        }
    }
    {
        Node *n = items_to_node(L->it.v, L->it.n, kv, nk, 1, tail);
        free(kids.v);
        return n;
    }
}

static void line_add_kid(Line *L, Line *c)
{
    if (L->nkid == L->capkid) {
        L->capkid = L->capkid ? L->capkid * 2 : 4;
        L->kid = (Line **)xrealloc(L->kid, L->capkid * sizeof(Line *));
    }
    L->kid[L->nkid++] = c;
}

Node *ml_read(const char *text, size_t len)
{
    Line root, *stack[256];
    u32 depth = 0, k;
    Node *top;
    Items out;
    memset(&root, 0, sizeof root);
    p = lstart = text;
    end = text + len;
    lno = 1;
    stack[0] = &root;
    for (;;) {
        Line *L;
        u32 ind = 0;
        while (p < end && (*p == ' ' || *p == '\t')) {
            if (*p == '\t')
                rerr("indent with spaces, not tabs");
            p++;
            ind++;
        }
        if (p >= end)
            break;
        if (*p == '\n' || *p == '#' || *p == '\r') {
            while (p < end && *p != '\n')
                p++;
            if (p < end)
                newline();
            continue;
        }
        L = (Line *)xmalloc(sizeof(Line));
        memset(L, 0, sizeof *L);
        L->indent = ind + 1;
        L->line = lno;
        L->col = COL();
        read_items(&L->it, 0, 0, &L->lead, &L->trail);
        if (p < end)
            newline();
        while (depth > 0 && stack[depth]->indent >= L->indent)
            depth--;
        if (depth > 0 && stack[depth]->nkid && stack[depth]->kid[0]->indent != L->indent)
            ml_error_lc(L->line, L->col, "indentation does not match the lines before");
        if (depth == 0 && L->indent != 1)
            ml_error_lc(L->line, L->col, "unexpected indentation");
        line_add_kid(stack[depth], L);
        if (depth + 1 >= sizeof stack / sizeof *stack)
            ml_error_lc(L->line, L->col, "nested too deeply");
        stack[++depth] = L;
    }
    top = node_list(1, 1);
    memset(&out, 0, sizeof out);
    {
        Node *prev = 0;
        for (k = 0; k < root.nkid; k++) {
            Line *c = root.kid[k];
            if (c->lead)
                ml_error_lc(c->line, c->col, "':' continues nothing at the top level");
            items_add(&out, convert(c, 1, &prev));
        }
    }
    for (k = 0; k < out.n; k++)
        node_add(top, out.v[k]);
    free(out.v);
    return top;
}
