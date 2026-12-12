# a program's own push, sum and up: its calls are of them, std's of std's
use std
push x = x + 1000
sum a b = a - b
up = 7
v = mp(tab(3 \i: i) \x: push(x))
pr v sum(10 3) up
w = fl(v \x: sum(x 1000) > 0)
pr w tab(2 \i: up)
s:[]i
@ i 0..3: s = cat(s v)
pr s.n
