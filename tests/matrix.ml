# matrices as slices of rows: element by element, row by row
a = tab 3 \i: tab(4 \j: i*4 + j)
pr a
pr a*2 a + a[0] -a[1]
b = a*0.5 + 1
pr b
a += 100
pr a sum(mp(a \r: sum(r)))
m = tab 2 \i: tab(2 \j: tab(2 \k: i+j+k))
pr m*m
