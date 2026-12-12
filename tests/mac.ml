# macros: templates over s-expressions
mac sq x = x*x
mac swap a b =
  t_ = a
  a = b
  b = t_
mac unless c body... = ? !c (do body)
mac each i n body... = @ i 0..n body
mac max a b = ? a>b a b
mac nl = pr ""

main =
  x = 3
  pr sq(x+1) sq(2.5)
  a = 1
  b = 2
  swap a b
  pr a b
  unless a>5
    pr "small"
    pr "still small"
  s = 0
  each k 10: s += sq(k)
  pr s max(3 7) max(2.5 1)
  nl
  pr "end"
  f = 1.5
  g = 2.5
  swap f g
  swap a b
  pr f g a b
