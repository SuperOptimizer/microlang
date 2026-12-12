# word counts: a hash table of text (open addressing), the words of stdin, the most frequent first
use std
rec E k:[]u8 v:i
hash s =
  x:u64 = 1469598103934665603
  @ c s: x = (x ^ c) * 1099511628211
  x
t = mk E 1024
nw = 0
add w =
  i = hash(w) & 1023
  @ t[i].k.n && !eq(t[i].k w): i = (i+1) & 1023
  ? !t[i].k.n:
    t[i].k = w
    nw += 1
  t[i].v += 1
l = rdl
@ !eof
  a = 0
  @ i 0..l.n+1
    ? i == l.n || l[i] == ' ':
      ? i > a: add l[a..i]
      a = i+1
  l = rdl
e:[]E
each t \x: ? x.k.n: push &e x
@ i 1..e.n
  j = i
  @ j > 0 && e[j-1].v < e[j].v
    sw e[j] e[j-1]
    j -= 1
pr nw e.n
@ i 0..5: pr e[i].v e[i].k
