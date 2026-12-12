#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *k; int v; } E;
static E t[1 << 16];

static unsigned hash(const char *s)
{
    unsigned h = 2166136261u;
    while (*s)
        h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}

int main(void)
{
    char w[256];
    int n = 0, b = 0, i;
    char *m = "";
    while (scanf("%255s", w) == 1) {
        unsigned h = hash(w) & 0xffff;
        while (t[h].k && strcmp(t[h].k, w))
            h = (h + 1) & 0xffff;
        if (!t[h].k) {
            t[h].k = strdup(w);
            n++;
        }
        t[h].v++;
    }
    for (i = 0; i < 1 << 16; i++)
        if (t[i].k && t[i].v > b) {
            b = t[i].v;
            m = t[i].k;
        }
    printf("%d %s %d\n", n, m, b);
    return 0;
}
