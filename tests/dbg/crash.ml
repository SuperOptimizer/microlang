# -g: a null pointer read at line 6; the debugger is to say so (tests/run.sh)
rec N v:i nx:*N
sum p:*N =
  t = 0
  @ i 0..3
    t += p.v
    p = p.nx
  t
a:*N = malloc(sz(N))
a.v = 4
a.nx = 0
pr sum(a)
