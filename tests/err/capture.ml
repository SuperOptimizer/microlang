# expect: a lambda that uses the variables around it is not a function's address (fn(i64)i64)
ap f:fn(i)i x = f(x)
main =
  k = 2
  pr ap((\x: x*k) 1)
