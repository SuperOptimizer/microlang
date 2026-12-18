# c = a b on the device in 16x16 tiles of shared memory, a 2-D grid; checked against the host
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
T = 16
gpu mm a:*f32 b:*f32 c:*f32 n:i32 =
  sh x:[16][16]f32
  sh y:[16][16]f32
  r = iy
  k = ix
  s:f32 = 0
  @ t 0..(n+T-1)/T
    x[ty][tx] = ? r<n && t*T+tx<n a[r*n + t*T+tx] 0
    y[ty][tx] = ? k<n && t*T+ty<n b[(t*T+ty)*n + k] 0
    sync
    @ j 0..T: s += x[ty][j]*y[j][tx]
    sync
  ? r<n && k<n: c[r*n+k] = s
gpu tot c:*f32 n:i32 out:*f64 = ? ix < n*n: xadd out c[ix]:f64
main =
  n = 50
  a:*f32 = gm n*n*4
  b:*f32 = gm n*n*4
  c:*f32 = gm n*n*4
  @ i 0..n*n
    a[i] = (i%5):f32 - 2
    b[i] = (i%3):f32/2
  g = (n+T-1)/T
  go mm (g g) (T T) a b c n
  out:*f64 = gm 8
  go tot (n*n+255)/256 256 c n out
  sync
  bad = 0
  w = 0.0
  @ i 0..n
    @ j 0..n
      s:f32 = 0
      @ q 0..n: s += a[i*n+q]*b[q*n+j]
      ? s != c[i*n+j]: bad += 1
      w += s
  pr c[0] c[n*n-1] bad *out w
