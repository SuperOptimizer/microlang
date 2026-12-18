# a 3-point stencil on the device: an array literal in a kernel, f32, xadd
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
gpu st a:*f32 b:*f32 h:*i n:i =
  ? ix < n:
    w = [0.25 0.5 0.25]
    s:f32 = 0
    @ k 0..3: s += w[k] * a[(ix+k+n-1)%n]
    b[ix] = s
    xadd &h[(ix*7)%4] 1
n = 1000
a = gm f32 n
h = gm i 4
@ i 0..n: a[i] = (i%10):f32
b = gm f32 n
go st (n+127)/128 128 a b h n
sync
t:f = 0
@ i 0..n: t += b[i]
pr t b[0] b[5] h[0] h[1] h[2] h[3]
