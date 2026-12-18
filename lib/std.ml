# std: use std. Over slices: an array given to an untyped parameter is a slice of all of it (p[0..n] for a pointer).
# f is a function, a lambda or a closure; each function is made again for each type it is used with.
each s f = @ x s: f(x)
map s f = @ i 0..s.n: s[i] = f(s[i])
fold s acc f =
  @ x s: acc = f(acc x)
  acc
sum s =
  z:i64
  t = ? s.n s[0]+z 0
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
# ascending, in place: a quicksort (the median of three; the shorter part first, so the stack stays short), short runs by insertion
sort s =
  @ s.n > 16
    m = s.n/2
    ? s[m] < s[0]: sw s[m] s[0]
    ? s[s.n-1] < s[0]: sw s[s.n-1] s[0]
    ? s[s.n-1] < s[m]: sw s[s.n-1] s[m]
    p = s[m]
    i = 0
    j = s.n-1
    @ 1
      @ s[i] < p: i += 1
      @ p < s[j]: j -= 1
      ? i >= j: br
      sw s[i] s[j]
      i += 1
      j -= 1
    ? j+1 < s.n-j-1:
      sort s[..j+1]
      s = s[j+1..]
    :
      sort s[j+1..]
      s = s[..j+1]
  @ i 1..s.n
    t = s[i]
    j = i
    @ j > 0 && t < s[j-1]
      s[j] = s[j-1]
      j -= 1
    s[j] = t
# sb s f: sorted by f of each, ascending, in place; stable (equal keys keep their order): sb s \x: -x.v puts the
# greatest v first. A merge sort, through a buffer as long as s
sb s f =
  ? s.n < 2: ^
  b = s
  b.p = malloc(s.n*sz(s[0]))
  w = 1
  @ w < s.n
    @ lo 0..s.n..2*w
      m = ? lo+w < s.n lo+w s.n
      hi = ? lo+2*w < s.n lo+2*w s.n
      i = lo
      j = m
      @ k lo..hi
        a = j >= hi || (i < m && !(f(s[j]) < f(s[i])))
        b[k] = ? a s[i] s[j]
        i += a
        j += 1-a
    memcpy s.p b.p s.n*sz(s[0])
    w *= 2
  free b.p
mac sw a b =
  t_ = a
  a = b
  b = t_
# growing: push &s v, for a slice s of memory from malloc (mk, push, tab, fm ...; not an array's or a string's):
# when its block (malloc_usable_size) has no room, the block is made twice as long
ext malloc_usable_size:u64 p:*u8
push p v =
  n = p.n
  ? !p.p || (n+1)*sz(p.p[0]) > malloc_usable_size(p.p): p.p = realloc p.p (? n n*2 4)*sz(p.p[0])
  p.p[n] = v
  p.n = n+1
pop p =
  p.n -= 1
  p.p[p.n]
# reading stdin, through a buffer of std's (so not to be mixed with getchar or scanf): rdc a byte (-1 at its end);
# rdi, rdf a number (0 at its end, and eof is then 1); rdw a word (a new []u8, empty at the end; what ends it is left, as
# scanf leaves it);
# rdl a line, a new []u8 without its \n; rda all of it, a new []u8
ext read:i64 fd:i32 b:*u8 n:u64
eof = 0
ib:[]u8
ip = 0
ie = 0
ifl =
  ? !ib.n:
    ib.p = malloc 65536
    ib.n = 65536
  ip = 0
  ie = read(0 ib.p 65536)
  ? ie < 0: ie = 0
  ie
rdc =
  ? ip == ie && !ifl: ^ -1
  ip += 1
  ib[ip-1]:i32
wb:[64]u8
rwb =
  c = rdc
  @ c == ' ' || c == 10 || c == 9 || c == 13: c = rdc
  n = 0
  @ c != -1 && c != ' ' && c != 10 && c != 9 && c != 13
    ? n < 63:
      wb[n] = c:u8
      n += 1
    c = rdc
  ? c != -1: ip -= 1
  ? !n: eof = 1
  wb[0..n]
rdw = cat(rwb "")
rdi = pi(rwb)
rdf = pf(rwb)
rdl =
  s:[]u8
  @ 1
    ? ip == ie && !ifl:
      ? !s.n: eof = 1
      ^s
    e = ip
    @ e < ie && ib[e] != 10: e += 1
    s = cat(s ib[ip..e])
    ? e < ie:
      ip = e+1
      ^s
    ip = ie
  s
rda =
  c = 65536 + ie - ip
  s:[]u8
  s.p = malloc c
  s.n = ie - ip
  memcpy s.p ib.p+ip s.n
  ip = ie
  @ 1
    ? s.n + 65536 > c:
      c *= 2
      s.p = realloc s.p c
    k = read(0 s.p+s.n 65536)
    ? k <= 0: ^s
    s.n += k
  s
# rf p: the bytes of the file p, a new []u8 (empty, and eof 1, when it cannot be read); wf p s: the bytes of s (a slice of anything) into
# the file p, made or emptied (1 when all of them went); cz s: s with a 0 after it, for C (new)
ext open:i32 p:*u8 f:i32 ...
ext close:i32 fd:i32
ext write:i64 fd:i32 b:*u8 n:u64
cz s:[]u8 =
  r = mk u8 s.n+1
  memcpy r.p s.p s.n
  r
rf p:[]u8 =
  z = cz(p)
  f = open(z.p 0)
  free z.p
  s:[]u8
  ? f < 0:
    eof = 1
    ^s
  c = 65536
  s.p = malloc c
  @ 1
    ? s.n + 65536 > c:
      c *= 2
      s.p = realloc s.p c
    k = read(f s.p+s.n 65536)
    ? k <= 0:
      close f
      ^s
    s.n += k
  s
wf p:[]u8 s =
  z = cz(p)
  f = open(z.p 577 420)
  free z.p
  ? f < 0: ^0
  b = s.p:*u8
  n = s.n*sz(s[0])
  a = 0
  @ a < n
    k = write(f b+a n-a)
    ? k <= 0:
      close f
      ^0
    a += k
  close f
  1
# sp s: the words of s (between spaces, tabs, newlines), slices of s
sp s =
  r = (&s)[0..0]
  r.p = 0
  a = 0
  @ i 0..s.n+1
    ? i == s.n || s[i] == ' ' || s[i] == 10 || s[i] == 9:
      ? i > a: push &r s[a..i]
      a = i+1
  r
# ls: the lines of stdin (without their newlines), slices of one new []u8
ls =
  s = rda
  ? s.n && s[s.n-1] == 10: s.n -= 1
  r = sc(s 10)
  ? !s.n: r.n = 0
  r
# sc s c: s cut at each c (empty pieces too: sc("a,,b" ',') is [a  b]); pi s, pf s: the number s begins with
sc s c =
  r = (&s)[0..0]
  r.p = 0
  a = 0
  @ i 0..s.n+1
    ? i == s.n || s[i] == c:
      push &r s[a..i]
      a = i+1
  r
ext strtod:f s:*u8 e:**u8
pf s:[]u8 =
  b:[64]u8
  n = ? s.n < 63 s.n 63
  memcpy &b s.p n
  strtod &b 0
pi s:[]u8 =
  i = 0
  @ i < s.n && s[i] == ' ': i += 1
  g = ? i < s.n && s[i] == '-' 1 0
  i += g
  v = 0
  @ i < s.n && s[i] >= '0' && s[i] <= '9'
    v = v*10 + s[i] - '0'
    i += 1
  ? g -v v
# text is []u8 (fm a b ... makes one, as pr would print it): cs a C string as a slice; eq (==: slices are equal when
# what they hold is) and cat of any slices
cs p:*u8 = p[0..strlen(p)]
eq a b = a == b
cat a b =
  s = a
  s.p = malloc (a.n+b.n)*sz(a[0])
  memcpy s.p a.p a.n*sz(a[0])
  memcpy s.p+a.n b.p b.n*sz(b[0])
  s.n = a.n+b.n
  s
# jn s sep: the pieces of s joined, sep between them (a new []u8); fs s t: where t is first in s (-1: nowhere);
# rp s a b: s with each a made b (new); tr s: s without the blanks around it (a slice of it); up s, lo s: in
# upper, lower case (new)
jn s:[][]u8 sep:[]u8 =
  r:[]u8
  @ i 0..s.n
    ? i: @ c sep: push &r c
    @ c s[i]: push &r c
  r
fs s:[]u8 t:[]u8 =
  @ i 0..s.n-t.n+1: ? s[i..i+t.n] == t: ^i
  -1
rp s:[]u8 a:[]u8 b:[]u8 =
  r:[]u8
  i = 0
  @ i < s.n
    ? a.n && i+a.n <= s.n && s[i..i+a.n] == a:
      @ c b: push &r c
      i += a.n
    :
      push &r s[i]
      i += 1
  r
tr s:[]u8 =
  a = 0
  b = s.n
  @ a < b && (s[a] == ' ' || s[a] == 9 || s[a] == 10 || s[a] == 13): a += 1
  @ b > a && (s[b-1] == ' ' || s[b-1] == 9 || s[b-1] == 10 || s[b-1] == 13): b -= 1
  s[a..b]
up s:[]u8 = mp(s \c: ? c >= 'a' && c <= 'z' c-32 c)
lo s:[]u8 = mp(s \c: ? c >= 'A' && c <= 'Z' c+32 c)
# tab n f: a new slice of f(0) ... f(n-1); mp s f: of f(x) for each x of s; fl s f: the x of s for which f(x)
# (? 0: v = f(..) gives v f's type, calling nothing)
tab n f =
  ? 0: v = f(0)
  s = (&v)[0..n]
  s.p = malloc n*sz(v)
  @ i 0..n: s[i] = f(i)
  s
mp s f =
  ? 0: v = f(s[0])
  r = (&v)[0..s.n]
  r.p = malloc s.n*sz(v)
  @ i 0..s.n: r[i] = f(s[i])
  r
fl s f =
  r = s[0..0]
  r.p = 0
  @ x s: ? f(x): push &r x
  r
# dot a b: the sum of a*b; tp m: m's columns as rows (m a slice of rows of one length); mm a b: the product of
# matrices (a's rows by b's columns)
dot a b = sum(a*b)
tp m = tab (? m.n m[0].n 0) \j: tab(m.n \i: m[i][j])
mm a b =
  t = tp(b)
  tab a.n \i: tab(t.n \j: dot(a[i] t[j]))
# maps [K]V: d[k] is k's value, made (zero) when k is not there; @ e d: each entry (a copy), e.k and e.v; d.n of them.
# has d k: is k there (not making it); dl &d k: take k out (1 if it was there); ks d: its keys, a new slice; top d: the entry of greatest v
# (h 0 when d is empty)
has d k =
  ? !d.c: ^0
  h = hs(k) | 1
  i = h & (d.c-1)
  @ d.p[i].h
    ? d.p[i].h == h && d.p[i].k == k: ^1
    i = (i+1) & (d.c-1)
  0
dl d k =
  ? !has(*d k): ^0
  m = d.c-1
  h = hs(k) | 1
  i = h & m
  @ !(d.p[i].h == h && d.p[i].k == k): i = (i+1) & m
  d.n -= 1
  # each entry after it, up to a free place, moves into the gap unless its own place is between the gap and it
  j = i
  @ 1
    d.p[i].h = 0
    @ 1
      j = (j+1) & m
      ? !d.p[j].h: ^1
      r = d.p[j].h & m
      ? !(? i <= j (i < r && r <= j) (i < r || r <= j)): br
    d.p[i] = d.p[j]
    i = j
ks d =
  r = (&d.p[0].k)[0..0]
  r.p = 0
  @ e d: push &r e.k
  r
top d =
  j = -1
  @ i 0..d.c: ? d.p[i].h && (j < 0 || d.p[i].v > d.p[j].v): j = i
  ? j < 0:
    d.p = calloc(1 sz(d.p[0]))
    j = 0
  d.p[j]
