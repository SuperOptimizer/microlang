use std
s:[[]u8]f
c:[[]u8]i
l = rdl
@ !eof
  f = sc(l ',')
  s[f[1]] += pf(f[2])
  c[f[1]] += 1
  l = rdl
k = ks(s)
sort k
@ g k: pr g s[g]/c[g]
pr pi(" -42x") pf("2.5e3") sc("a,,b" ',')
