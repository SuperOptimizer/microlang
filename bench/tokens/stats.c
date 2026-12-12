/* mean, standard deviation, and the extreme z-scores of the numbers on stdin */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
int main(void) {
    double *v = 0, x, m = 0, s = 0, lo = 1e300, hi = -1e300;
    long n = 0, cap = 0, i;
    while (scanf("%lf", &x) == 1) {
        if (n == cap) v = realloc(v, (cap = cap ? cap * 2 : 16) * sizeof *v);
        v[n++] = x;
    }
    for (i = 0; i < n; i++) m += v[i];
    m /= n;
    for (i = 0; i < n; i++) s += (v[i] - m) * (v[i] - m);
    s = sqrt(s / n);
    for (i = 0; i < n; i++) {
        double z = (v[i] - m) / s;
        if (z > hi) hi = z;
        if (z < lo) lo = z;
    }
    printf("%g %g %g %g\n", m, s, hi, lo);
    return 0;
}
