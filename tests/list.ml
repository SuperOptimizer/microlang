rec N v:i nx:*N
l:*N = 0
@ i 0..5
  n:*N = malloc(sz(N))
  n.v = i*i
  n.nx = l
  l = n
s = 0
p = l
@ p
  s += p.v
  p = p.nx
pr s l.v l.nx.v
