# adjacency lists: a map of slices; topological order by Kahn
es = [[1 2] [1 3] [2 4] [3 4] [4 5] [0 1]]
g:[i][]i
@ e es
  push &g[e[0]] e[1]
  ind[e[1]] += 1
  ind[e[0]] += 0
@ x ind: ? x.v == 0: push &q x.k
@ q.n
  u = pop(&q)
  push &out u
  @ v g[u]
    ind[v] -= 1
    ? ind[v] == 0: push &q v
pr out
rec S n:i t:f
st:[[]u8]S
@ w sp("a b a c a b"): st[w] = S(st[w].n + 1 st[w].t + w.n*0.5)
k = ks(st)
sort k
@ w k: pr fm(w "=" st[w].n) st[w]
pr jn(mp(k \w: fm(w ":" st[w].n)) ",")
