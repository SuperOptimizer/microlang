gpu sq p n = ? ix < n: p[ix] = p[ix]*p[ix]
n = 1000
p = gm f32 n
@ i 0..n: p[i] = i
go sq (n+255)/256 256 p n
sync
pr p[3] p[999]
