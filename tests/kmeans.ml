# k-means on points in the plane: two coordinate slices, k centres
use std
n = 300
sd:u = 7
rnd() =
  sd = sd*6364136223846793005 + 1442695040888963407
  (sd >> 33):f / 2147483648.0
xs = tab n \i: rnd() + (i%3):f*2
ys = tab n \i: rnd() + (i%3 == 1):f*3
k = 3
cx = tab k \j: xs[j]
cy = tab k \j: ys[j]
lab = mk i n
@ it 0..20
  @ i 0..n
    d = (cx - xs[i])*(cx - xs[i]) + (cy - ys[i])*(cy - ys[i])
    lab[i] = find(d mn(d))
  @ j 0..k
    m = fl(tab(n \i: i) \i: lab[i] == j)
    cx[j] = sum(xs[m])/m.n
    cy[j] = sum(ys[m])/m.n
pr cx cy
pr tab(k \j: cnt(lab \l: l == j))
