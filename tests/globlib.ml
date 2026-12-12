# the library's and the prelude's functions do not see the program's globals (std's sort loops with i, _mat has
# h, m and i): a function sees the globals of its file and of what it uses
use std
i = 5
h = 7
m = 9
g() = i + h + m
a = [3 1 2]
sort a
d:[i]i
@ k 0..20: d[k] = k
pr a i h m g d.n eof
