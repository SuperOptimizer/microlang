n = 100000
s:*u8 = calloc n 1
c = 0
@ i 2..n
  ? s[i]: co
  c += 1
  @ j i*i..n..i: s[j] = 1
pr c
