# expect: for a block of lines under '?', end its line with ':'
f x =
  ? x < 0
    y = -x
    y += 1
    ^y
  x
pr f(-3)
