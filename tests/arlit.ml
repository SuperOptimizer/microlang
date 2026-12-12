# array literals [a b c]
use std
a = [3 1 2]
pr a sum(a) [1.5 2 3][1]
b:f32 = 2
c = [b 1 0.5]
pr c sz(c)
s = ["ab"[0..2] "c"[0..1]]
pr s s.n
x = 4
@ v [x x*2 -x]: printf "%ld " v
pr ""
rec P x:i y:i
ps = [P(1 2) P(3 4)]
pr ps[1].y
