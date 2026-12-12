# expect: cannot become
rec P x
rec Q x
main =
  p = P(1)
  q:Q = p
