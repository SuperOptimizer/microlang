# a**k: a whole power multiplied out (a evaluated once); else pow
rec P x:f y:f
dist a b = sqrt((a.x-b.x)**2 + (a.y-b.y)**2)
pr dist(P(0 0) P(3 4)) 2**10 3**2**2 2.0**0.5 2**-1 (1+2)**3
v = tab 5 \i: i
pr v**2 sum(v**3) (v*1.5)**0.5
n = 0
f() =
  n += 1
  n
pr f()**2 n
