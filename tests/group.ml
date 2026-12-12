use std
s:[[]u8]f
c:[[]u8]i
@ l ls
  f = sc(l ',')
  s[f[1]] += pf(f[2])
  c[f[1]] += 1
k = ks(s)
sort k
@ g k: pr g s[g]/c[g]
