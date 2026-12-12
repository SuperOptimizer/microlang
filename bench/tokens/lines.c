#include <stdio.h>
#include <string.h>
int main(void) {
    char l[4096];
    while (fgets(l, sizeof l, stdin)) {
        size_t n = strcspn(l, "\n");
        l[n] = 0;
        printf("%zu %s\n", n, l);
    }
    return 0;
}
