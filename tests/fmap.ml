# a function of numbers called with slices: a new slice of its value for each element
use std
sq x:f = x*x
cl x:i lo:i hi:i = ? x<lo lo x>hi hi x
v = pf(sc("1.5,2,3.25,-4" ','))
pr v sqrt(v*v) sq(v)+1 exp(v - mx(v))
a = tab 10 \i: i
pr cl(a 2 7) cl(a*3 a 20) abs(a - 5)
pr sum(sqrt(sq(v) + 1)) pi(sp("10 20 x30 40"))
