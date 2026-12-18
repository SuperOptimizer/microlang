# kernels: gpu name params = body; go k grid block args; tx..iz the thread's place; sync; xadd; gm
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
poly x:f32 = x*x*0.5 + x + 1   # an ordinary function, called from host and device alike
gpu map p:*f32 n:i32 = ? ix < n: p[ix] = poly(p[ix])
gpu count p:*f32 n:i32 hits:*i32 total:*i64 =
  i = ix
  ? i < n && p[i] > 50: xadd hits 1
  ? i < n: xadd total i
  sync
gpu where o:*i32 =
  o[ix] = bx*1000 + tx*10 + dx
main =
  n = 100
  p:*f32 = gm n*sz(f32)
  @ i 0..n: p[i] = i:f32/10
  go map (n+31)/32 32 p n
  sync
  pr p[0] p[10] p[99] poly(9.9)
  h:*i32 = gm 4
  t:*i64 = gm 8
  go count 4 32 p n h t
  sync
  pr *h *t
  o:*i32 = gm 6*4
  go where 2 3 o
  sync
  pr o[0..6]
