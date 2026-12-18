# a sum on the device: each block adds its 256 numbers in shared memory, a tree of halves, sync between
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
gpu red p:*f32 n:i32 out:*f32 =
  sh s:[256]f32
  s[tx] = ? ix<n p[ix] 0
  sync
  k = dx/2
  @ k > 0
    ? tx < k: s[tx] += s[tx+k]
    sync
    k >>= 1
  ? tx == 0: out[bx] = s[0]
main =
  n = 100000
  b = (n+255)/256
  p:*f32 = gm n*4
  out:*f32 = gm b*4
  @ i 0..n: p[i] = (i%7):f32/4
  go red b 256 p n out
  sync
  t = 0.0
  @ x out[0..b]: t += x
  w = 0.0
  @ i 0..n: w += (i%7)/4.0
  pr b t w
