# expect: a lambda sees its parameters and the globals
main =
  k = 2
  f:fn(i)i = \x: x*k
  pr f(1)
