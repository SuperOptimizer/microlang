# slices: []T is {p:*T n:i64}; a[lo..hi], a[], s[i], s.n, @ x s, pr s
sum s:[]i =
  t = 0
  @ x s: t += x
  t
rev s:[]i = @ i 0..s.n/2
  t = s[i]
  s[i] = s[s.n-1-i]
  s[s.n-1-i] = t
evens:[]i s:[]i = s[0..(s.n+1)/2]
main =
  a:[8]i
  @ i 0..8: a[i] = i*i
  pr a
  pr sum(a) sum(a[2..5]) a[2..5]
  s = a[1..7]
  rev s
  pr a s.n s[0]
  t = s[1..4]
  pr t t[0] sum(evens(a))
  p:*f = malloc 3*sz(f)
  p[0] = 1.5
  p[1] = 2
  p[2] = 4
  m = 0.0
  @ v p[0..3]: m += v/3
  pr m p[0..3]
  w:[]u8 = "hello world"[0..5]
  pr w w.n
  @ c w
    ? c == 'l': br
    putchar c
  pr
  e = a[0..0]
  pr e e.n
