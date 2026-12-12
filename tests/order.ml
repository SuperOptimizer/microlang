# < > of slices and arrays, by what they hold; pr and fm of slices in slices and records
use std
w = sp(fm("pear apple fig apple banana"))
sort w
pr w w[0] < w[1] "b"[0..1] > "abc" [1 2] < [1 2 0]
v = [[3 1][]  [1 9][]  [3 0][]]
sort v
pr v
rec R a:[]i m:[i]i
r:R
r.a = [4 5][]
r.m[3] = 9
pr r [r r]
t = fm(r " " [1 2][] " " 2.5 " x")
pr t.n t
