#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char name[64]; double s; int c; } G;
static G g[1000];
static int ng;

static int cmp(const void *a, const void *b)
{
    return strcmp(((const G *)a)->name, ((const G *)b)->name);
}

int main(void)
{
    char l[1024];
    int i;
    while (fgets(l, sizeof l, stdin)) {
        char *a = strchr(l, ','), *b;
        if (!a)
            continue;
        b = strchr(a + 1, ',');
        *b = 0;
        for (i = 0; i < ng && strcmp(g[i].name, a + 1); i++)
            ;
        if (i == ng)
            strcpy(g[ng++].name, a + 1);
        g[i].s += atof(b + 1);
        g[i].c++;
    }
    qsort(g, ng, sizeof *g, cmp);
    for (i = 0; i < ng; i++)
        printf("%s %g\n", g[i].name, g[i].s / g[i].c);
    return 0;
}
