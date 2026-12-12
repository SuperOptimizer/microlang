# tab, mp (a new slice of f of each), fl (those for which f)
use std
a = tab 10 \i: i*i
pr a tab(0 \i: 1/i) mp(a \x: x%7) fl(a \x: x%2 == 0)
w = sp("the quick brown fox jumps")
pr fl(w \s: s.n > 3) mp(w \s: s.n) mp(w \s: s[0])
rec P x:i y:i
ps = mp(a \x: P(x x+1))
pr ps.n fl(ps \p: p.x > 40).n
