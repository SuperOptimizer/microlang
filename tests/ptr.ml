# pointers, arrays, strings, the C library
sum p:*i n =
  s = 0
  @ i 0..n: s += p[i]
  s

len s:*u8 =
  n = 0
  @ s[n]: n += 1
  n

main =
  p:*i = malloc 8*10
  @ i 0..10: p[i] = i*i
  pr sum(p 10)
  q = p+3
  pr *q q[1] q-p
  *q = 100
  pr p[3]
  free p
  a:[5]i32
  @ i 0..5: a[i] = i+1
  pr a[0]+a[4]
  r = &a[2]
  pr *r
  v = 5
  w = &v
  *w += 1
  pr v
  s = "hello"
  pr s len(s) strlen(s) s[1]
  puts "bye"
