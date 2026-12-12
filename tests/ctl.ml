# ? as a value, chains with ':' blocks, && ||, early return
sign x =
  ? x<0: ^-1
  ? x==0: ^0
  1

grade n =
  ? n>=90:
    "A"
  : n>=80:
    "B"
  :
    "C"

clamp x lo hi = ? x<lo lo (? x>hi hi x)

main =
  pr sign(-5) sign(0) sign(9)
  pr grade(95) grade(85) grade(10)
  pr clamp(-3 0 10) clamp(5 0 10) clamp(50 0 10)
  a = 3
  pr (a>1 && a<5) (a<1 || a>5) !a !0
  m = ? a>2 1.5 2
  pr m
