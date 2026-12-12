# std: use std. Over slices: an array given to an untyped parameter is a slice of all of it (p[0..n] for a pointer).
# f is a function, a lambda or a closure; each function is made again for each type it is used with.
each s f = @ x s: f(x)
map s f = @ i 0..s.n: s[i] = f(s[i])
fold s acc f =
  @ x s: acc = f(acc x)
  acc
sum s =
  t = ? s.n s[0] 0
  @ i 1..s.n: t += s[i]
  t
mn s =
  m = ? s.n s[0] 0
  @ x s: ? x < m: m = x
  m
mx s =
  m = ? s.n s[0] 0
  @ x s: ? x > m: m = x
  m
cnt s f =
  c = 0
  @ x s: ? f(x): c += 1
  c
any s f =
  @ x s: ? f(x): ^1
  0
all s f =
  @ x s: ? !f(x): ^0
  1
find s v =
  @ i 0..s.n: ? s[i] == v: ^i
  -1
fill s v = @ i 0..s.n: s[i] = v
iota s = @ i 0..s.n: s[i] = i
rev s = @ i 0..s.n/2: sw s[i] s[s.n-1-i]
# ascending, in place (Shell's sort: gaps halved)
sort s =
  g = s.n/2
  @ g > 0
    @ i g..s.n
      t = s[i]
      j = i
      @ j >= g && s[j-g] > t
        s[j] = s[j-g]
        j -= g
      s[j] = t
    g /= 2
mac sw a b =
  t_ = a
  a = b
  b = t_
# growing: push &s v, for a slice s (start with s:[]T); its room is its length rounded up to a power of two
push p v =
  n = p.n
  ? n & (n-1) == 0: p.p = realloc p.p (? n n*2 1)*sz(p.p[0])
  p.p[n] = v
  p.n = n+1
pop p =
  p.n -= 1
  p.p[p.n]
# reading: rdi, rdf a number from stdin (0 at its end, and eof is then 1); rdl a line, a new []u8 without its \n
ext scanf:i32 f:*u8 ...
eof = 0
rdi =
  x = 0
  ? scanf("%ld" &x) != 1: eof = 1
  x
rdf =
  x = 0.0
  ? scanf("%lf" &x) != 1: eof = 1
  x
rdl =
  s:[]u8
  c = getchar
  @ c != 10 && c != -1
    push &s c:u8
    c = getchar
  ? c == -1 && s.n == 0: eof = 1
  s
# text is []u8 (fm a b ... makes one, as pr would print it): cs a C string as a slice; eq and cat of any slices
cs p = p[0..strlen(p)]
eq a b = a.n == b.n && memcmp(a.p b.p a.n*sz(a[0])) == 0
cat a b =
  s = a
  s.p = malloc (a.n+b.n)*sz(a[0])
  memcpy s.p a.p a.n*sz(a[0])
  memcpy s.p+a.n b.p b.n*sz(b[0])
  s.n = a.n+b.n
  s
# tab n f: a new slice of f(0) ... f(n-1) (f(0) is called once even when n is 0: its type is the slice's)
tab n f =
  v = f(0)
  s = (&v)[0..0]
  s.p = 0
  @ i 0..n: push &s (? i f(i) v)
  s
