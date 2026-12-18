# generic kernels (each launch's argument types make a copy), gm T n, mk T n
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
gpu sq p n = ? ix < n: p[ix] = p[ix]*p[ix]
gpu add p v n = ? ix < n: p[ix] += v
n = 1000
p = gm f32 n
q = gm i32 n
@ i 0..n
  p[i] = i
  q[i] = i
go sq 4 256 p n
go sq 4 256 q n
go add 4 256 p 0.5:f32 n
sync
pr p[3] q[999] p[999]
s = mk u8 5
t = mk f 3
s[1] = 7
pr s.n s[0] s[1] t
