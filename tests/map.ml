# maps [K]V: d[k] makes k (zero) if it is not there; has, dl from std; @ e d over the entries
use std
d:[i]f
d[3] = 1.5
d[10] = 2.0
d[3] += 1
pr d d.n has(d 4) d.n
w:[[]u8]i
w["the"] += 1
t = fm "cat"
w[t] += 2
w["the"] += 1
pr w["the"] w["cat"] w.n
pr "ab"[0..2] == "ab" fm(1 " " 2) != "1 2" hs("x"[0..1]) == hs(fm("x")) hs(5) == hs(5:i8)
# against a Python dict: 200000 random inserts, deletions, lookups
e:[i]i
x:u = 12345
r = 0
@ step 0..200000
  x = x * 6364136223846793005 + 1442695040888963407
  k = (x >> 33) % 700
  o = (x >> 20) % 3
  ? o == 0: e[k] += step
  ? o == 1: r += dl(&e k)
  ? o == 2: r += has(e k) * 7
s = 0
sv = 0
@ p e
  s += p.k * p.v % 1000003
  sv += p.v
pr e.n r s sv
q = top(e)
z:[[]u8]f
u = top(z)
pr q.k q.v u.h u.v sp("  a bc\td \n"[0..10])
