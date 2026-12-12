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
