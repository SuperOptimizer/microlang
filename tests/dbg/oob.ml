# -g: indexes checked (tests/run.sh)
a = tab 5 \i: i
b:[3]i
@ i 0..3: b[i] = a[i]
pr b a[4]
k = 5
pr a[k]
