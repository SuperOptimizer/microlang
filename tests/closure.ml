# a lambda that uses the variables around it is a closure: it reaches them, to read and to write, while the
# function that made it runs; untyped parameters take closures (each of its own copy of the function)
each p n f = @ i 0..n: f(p[i])
map p n f = @ i 0..n: p[i] = f(p[i])
count p n f =
  c = 0
  @ i 0..n: ? f(p[i]): c += 1
  c
next n = n+1
main =
  a:[6]i
  @ i 0..6: a[i] = i*i
  t = 0
  each a 6 \x: t += x
  k = 3
  map a 6 \x: x*k + t
  pr t a[]
  lim = 60
  pr count(a 6 \x: x > lim) count(a 6 \x: x%2 == 0)
  hi = 0.0
  each a 6 \x: ? x:f > hi: hi = x:f
  pr hi
  add = \x: x + k
  k = 10
  pr add(1) add(add(1))
  m = 2
  outer = \x: (\y: y*m)(x) + m
  pr outer(5)
