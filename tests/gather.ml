# s[I]: a new slice of s's elements at the indices I
use std
a = tab 10 \i: i*i
ix = [3 1 4 1 0]
pr a[ix] a[ix[]*2 + 1] sum(a[fl(tab(10 \i: i) \i: i%2)])
w = sp("zero one two three four")
pr w[ix]
b:[5]f
@ i 0..5: b[i] = i*1.5
pr b[ix] sqrt(b[ix])
c:[[]u8]i
c["x"] = 3
pr c["x"]
pr sqrt(b) abs(ix) a[[9 8]]
