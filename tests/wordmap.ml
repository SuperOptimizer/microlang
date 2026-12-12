# words.ml with a map: the words of stdin, the most frequent first
use std
c:[[]u8]i
l = rdl
@ !eof
  a = 0
  @ i 0..l.n+1
    ? i == l.n || l[i] == ' ':
      ? i > a: c[l[a..i]] += 1
      a = i+1
  l = rdl
rec W k:[]u8 v:i
e:[]W
@ p c: push &e W(p.k p.v)
@ i 1..e.n
  j = i
  @ j > 0 && (e[j-1].v < e[j].v || (e[j-1].v == e[j].v && memcmp(e[j-1].k.p e[j].k.p 1) > 0))
    sw e[j] e[j-1]
    j -= 1
pr c.n
@ i 0..5: pr e[i].v e[i].k
