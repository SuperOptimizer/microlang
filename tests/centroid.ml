# sum of records of numbers (0 in std's sum stands for the record of zeros), and a centroid
rec V x:f y:f z:f
ps = [V(1 2 3) V(4 5 6) V(7 8 10)]
c = sum(ps) / ps.n
pr c.x c.y c.z
e:[]V
pr sum(e).x
z = ? e.n e[0] 0
pr z.y
