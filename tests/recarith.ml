# records of numbers: + - * / % field by field, a number for every field
rec V x:f y:f z:f
len v = sqrt(v.x**2 + v.y**2 + v.z**2)
a = V(1 2 3)
b = V(4 6 3)
pr a + b b - a a*2 1/a len(b - a) (a + b)/2
p = a
@ i 0..3: p += V(0 0 1)
pr p
rec C n:i k:u8
pr C(5 7) * C(2 3) C(5 7) % 3
