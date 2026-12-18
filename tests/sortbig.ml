# sort: a million numbers, text, empty, all equal
sd:u = 1
r() =
  sd = sd*6364136223846793005 + 1442695040888963407
  (sd >> 33):i % 1000000
a = tab 1000000 \i: r()
sort a
ok = 1
@ i 1..a.n: ? a[i-1] > a[i]: ok = 0
pr ok a[0] a[-1]
w = sp("pear apple fig apple banana kiwi")
sort w
pr w
e = tab 0 \i: i
sort e
b = tab 40 \i: 7
sort b
pr e b.n
