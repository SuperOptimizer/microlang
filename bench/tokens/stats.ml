# mean, standard deviation, and the extreme z-scores of the numbers on stdin
use std
v = pf(ls)
m = sum(v)/v.n
d = v - m
s = sqrt(sum(d*d)/v.n)
z = d/s
pr m s mx(z) mn(z)
