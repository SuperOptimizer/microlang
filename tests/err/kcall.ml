# expect: is a kernel: go k grid block args
gpu k p:*i = p[ix] = 1
main =
  p:*i = gm 8
  k p
