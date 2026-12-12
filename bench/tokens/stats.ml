# mean, standard deviation, and the extreme z-scores of the numbers on stdin
use std
v:[]f
@ l ls: push &v pf(l)
m = sum(v)/v.n
d = v - m
s = sqrt(sum(d*d)/v.n)
z = d/s
pr m s mx(z) mn(z)
