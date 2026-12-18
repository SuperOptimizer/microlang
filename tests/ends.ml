# s[-1], s[lo..], s[..hi], s[1..-1]: from the end, to the end, from the start
s = "hello world"
w = sp(s)
pr w[-1] w[0][1..] w[0][..2] w[0][1..-1] s[-5..] s[..-6]
a = [10 20 30 40]
pr a[-1] a[-2] a[1..] a[..2] a[..-1].n
a[-1] = 99
w[-1] = "WORLD"
pr a w[1..] sp("x y z")[1..]
n = 3
pr a[..n-1] a[n-2..]
p = &a[1]
pr p[-1]
