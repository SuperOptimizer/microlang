#include <stdio.h>
#include <stdlib.h>
int main(void) {
    long n = 100000, c = 0;
    unsigned char *s = calloc(n, 1);
    for (long i = 2; i < n; i++) {
        if (s[i]) continue;
        c++;
        for (long j = i * i; j < n; j += i) s[j] = 1;
    }
    printf("%ld\n", c);
    return 0;
}
