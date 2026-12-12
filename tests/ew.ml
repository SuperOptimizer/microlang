# element-wise arithmetic of slices
use std
a = tab 8 \i: i
b = tab 8 \i: i*i:f
pr a*2 a+a a-1 -a
pr b/2 a*b
pr a*a + 1 3*a - a*a
c = a[0..3] + a[5..8]
pr c c.n
a += 10
pr a
b *= b
pr b
pr sum(a*a) 1 << a[0..4]
e:[]i
pr e+1 (e+1).n
x:[]f32 = mk f32 4
x += 0.5
pr x x*x
scl v k = v*k + v
dot a b = sum(a*b)
f = tab 4 \i: i:f/2
pr scl(a[0..4] 2) scl(f 2.0) dot(f f) sqrt(dot(f f))
