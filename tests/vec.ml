# growing slices, and reading stdin (tests/vec.in)
use std
main =
  name = rdl
  n = rdi
  v:[]f
  @ i 0..n: push &v rdf
  pr name v sum(v) v.n
  w:[]i
  @ i 0..1000: push &w i*i
  t = 0
  @ w.n > 990: t += pop(&w)
  pr w.n t w[989]
  rdl
  l = rdl
  @ !eof
    pr l.n l
    l = rdl
