# expect: a pointer needs its bounds
main =
  p:*i = malloc 8
  s = p[]
