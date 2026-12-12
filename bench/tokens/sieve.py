n = 100000
s = bytearray(n)
c = 0
for i in range(2, n):
    if s[i]: continue
    c += 1
    for j in range(i * i, n, i): s[j] = 1
print(c)
