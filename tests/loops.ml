# loops: @ cond body, @ i a..b body, br, co, compound assignment
main =
  s = 0
  @ i 0..10
    ? i%2==0: co
    s += i
  pr s
  n = 0
  @ 1
    n += 1
    ? n>=5: br
  pr n
  k = 10
  @ k>0: k -= 3
  pr k
  t = 0
  @ i 0..4
    @ j 0..i
      t += j
  pr t
