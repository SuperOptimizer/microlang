# the standard library
use std
main =
  a:[8]i
  iota a
  map a \x: (x*5)%8
  pr a sum(a) mn(a) mx(a)
  sort a
  pr a find(a 6) find(a 9)
  rev a
  pr a
  t = 0.0
  f:[5]f32
  fill f 1.5
  each f \x: t += x
  lim = 3
  pr t cnt(a \x: x > lim) any(a \x: x == 7) all(a \x: x < 7) fold(a 1 \p x: p*(x+1))
  p:*i = malloc 4*8
  iota p[0..4]
  pr sum(p[0..4]) p[0..4]
