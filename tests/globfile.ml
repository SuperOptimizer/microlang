# a function of another file assigning a name makes a local, even when this file has a global of that name
use "lib/gv.ml"
n = 100
f() = n
pr loc(3) n f
bump
bump
pr k
