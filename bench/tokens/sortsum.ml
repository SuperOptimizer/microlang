use std
a:[8]i
@ i 0..8: a[i] = (i*5)%8
sort a
pr a sum(a) cnt(a \x: x > 3)
