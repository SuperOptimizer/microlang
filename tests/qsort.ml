rec P n:[]u8 a:i
qs s lt =
  ? s.n < 2: ^
  p = s[s.n/2]
  i = 0
  j = s.n-1
  @ i <= j
    @ lt(s[i] p): i += 1
    @ lt(p s[j]): j -= 1
    ? i <= j:
      t = s[i]
      s[i] = s[j]
      s[j] = t
      i += 1
      j -= 1
  qs s[0..j+1] lt
  qs s[i..s.n] lt
ps = [P("bo"[0..2] 31) P("al"[0..2] 25) P("cy"[0..2] 40) P("di"[0..2] 19)]
qs ps \a b: a.a < b.a
@ p ps: pr p.n p.a
v = [5 3 9 1 7]
qs v \a b: a > b
pr v
pr fm(1.5 " " 2.25e10) 1/3.0
