# arrays element by element, as slices of all of them; sum of small integers in an i64; wf of any slice, rf
a = [1 2 3]
pr a*a a*2+1
a += 10
pr a
rec Q k:i64 v:[3]f
q:Q
q.v += 1.5
q.v *= q.v
pr q.v sum(q.v)
b:[3]u8
b[0] = 200
b[1] = 200
pr sum(b) sum(b+1)
w = mk u16 1000
iota(w)
p = fm("/tmp/ml_arrew_" getpid())
pr wf(p w)
r = rf(p)
remove cz(p).p
x = (r.p:*u16)[0..r.n/2]
pr x.n mx(x) sum(x) sum(w*1)
