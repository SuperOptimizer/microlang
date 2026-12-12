# sb s f: a stable sort by a key
use std
c:[[]u8]i
@ w sp(rda): c[w] += 1
rec W k:[]u8 v:i
e:[]W
@ p c: push &e W(p.k p.v)
sb e \x: x.k
sb e \x: -x.v
@ i 0..5: pr e[i].v e[i].k
ws = sp("pear fig banana kiwi")
sb ws \w: w.n
pr ws
rec P a:i b:i
v:[]P
x:u = 7
@ i 0..1000
  x = x * 6364136223846793005 + 1442695040888963407
  push &v P((x >> 40) % 10 i)
sb v \p: p.a
ok = 1
@ i 1..v.n: ? v[i-1].a > v[i].a || (v[i-1].a == v[i].a && v[i-1].b > v[i].b): ok = 0
pr ok v[0] v[999]
