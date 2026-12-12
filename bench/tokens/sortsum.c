#include <stdio.h>
#include <stdlib.h>
static int cmp(const void *a, const void *b) { long x = *(const long *)a, y = *(const long *)b; return (x > y) - (x < y); }
int main(void) {
    long a[8], sum = 0, cnt = 0;
    for (int i = 0; i < 8; i++) a[i] = (i * 5) % 8;
    qsort(a, 8, sizeof a[0], cmp);
    printf("[");
    for (int i = 0; i < 8; i++) { printf(i ? " %ld" : "%ld", a[i]); sum += a[i]; cnt += a[i] > 3; }
    printf("] %ld %ld\n", sum, cnt);
    return 0;
}
