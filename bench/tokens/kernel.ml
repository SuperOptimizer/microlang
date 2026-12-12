gpu sq p:*f32 n:i32 = ? ix < n: p[ix] = p[ix]*p[ix]
n = 1000
p:*f32 = gm n*4
@ i 0..n: p[i] = i
go sq (n+255)/256 256 p n
sync
pr p[3] p[999]
