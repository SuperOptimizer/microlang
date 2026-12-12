# maps made by their first d[k] = v
@ w sp("a b a c b a"): c[w] += 1
pr c.n c["a"] top(c).k
@ i 0..10: sq[i] = i*i
pr sq[7] sq.n
nm["x"] = "ex"
nm["y"] = "why"
pr nm["y"] nm.n
f() =
  @ i 0..3
    h[i%2] += 0.5
  h
pr f() f()
