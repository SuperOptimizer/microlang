#include <stdio.h>
#include <math.h>
typedef struct { double x, y; } P;
double dist(P a, P b) { return sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
int main(void) {
    P p = {0, 0}, q = {3, 4};
    printf("%g {%g %g}\n", dist(p, q), q.x, q.y);
    return 0;
}
