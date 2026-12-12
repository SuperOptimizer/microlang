# expect: a launch shape is a number, (x y) or (x y z)
gpu k p:*i = p[ix] = 1
main =
  p:*i = gm 8
  n = 2
  go k (n n n n) 1 p
