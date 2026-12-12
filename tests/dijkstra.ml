use std
rec Ed to:i w:i
rec H d:i v:i
n = 6
g = mk []Ed n
@ e [[0 1 7] [0 2 9] [0 5 14] [1 2 10] [1 3 15] [2 3 11] [2 5 2] [3 4 6] [4 5 9]]
  push &g[e[0]] Ed(e[1] e[2])
  push &g[e[1]] Ed(e[0] e[2])
hp:[]H
up i =
  @ i > 0 && hp[(i-1)/2].d > hp[i].d
    sw hp[i] hp[(i-1)/2]
    i = (i-1)/2
dn =
  i = 0
  @ 1
    m = i
    @ c [2*i+1 2*i+2]: ? c < hp.n && hp[c].d < hp[m].d: m = c
    ? m == i: br
    sw hp[i] hp[m]
    i = m
dist = mk i n
fill dist 1000000
dist[0] = 0
push &hp H(0 0)
@ hp.n
  t = hp[0]
  hp[0] = hp[hp.n-1]
  hp.n -= 1
  dn
  ? t.d > dist[t.v]: co
  @ e g[t.v]
    ? t.d + e.w < dist[e.to]:
      dist[e.to] = t.d + e.w
      push &hp H(dist[e.to] e.to)
      up hp.n-1
pr dist
