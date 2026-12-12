# tab n f: a slice made by a function
use std
a = tab(8 \i: (i*5)%8)
sort a
pr a sum(a) cnt(a \x: x > 3)
b = tab(4 \i: i/2.0)
pr b tab(3 \i: fm("# " i))
