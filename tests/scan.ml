# a prefix sum of each block of 256 on the device (Hillis-Steele in shared memory), and a histogram of bytes
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
gpu scan a:*i32 o:*i32 n:i =
  sh s:[256]i32
  s[tx] = ? ix < n a[ix] 0
  sync
  d = 1
  @ d < 256
    v = ? tx >= d s[tx-d] 0
    sync
    s[tx] += v
    sync
    d *= 2
  ? ix < n: o[ix] = s[tx]
gpu hist b:*u8 h:*u32 n:i = ? ix < n: xadd &h[b[ix]] 1:u32
n = 1000
a = gm i32 n
o = gm i32 n
@ i 0..n: a[i] = (i*7)%11 - 5
go scan (n+255)/256 256 a o n
b = gm u8 n
h = gm u32 256
@ i 0..n: b[i] = (i*i)%7:u8
go hist (n+255)/256 256 b h n
sync
bad = 0
t = 0
@ i 0..n
  t = ? i%256 t+a[i] a[i]
  ? o[i] != t: bad += 1
pr bad o[255] o[999] h[0] h[1] h[2] h[4] h[3]
