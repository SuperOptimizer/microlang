# a parameter without a type is generic: each set of argument types gets its own copy of the function
sq x = x*x
mx a b = ? a > b a b
rec V x:f y:f
rec W x:i32 y:i32 z:i32
len2 v = v.x*v.x + v.y*v.y      # any record with x and y
sum p n =
  t = p[0]-p[0]
  @ i 0..n: t += p[i]
  t
twice f x = f(f(x))
fact n = ? n<2 1 n*fact(n-1)
main =
  pr sq(7) sq(1.5) sq(3:u8) mx(2 9) mx(2.5 -1) mx(200:u8 7:u8)
  pr len2(V(3 4)) len2(W(1 2 3))
  a:[4]f32
  b:[4]i32
  @ i 0..4
    a[i] = i:f32/2
    b[i] = i*10
  pr sum(a 4) sum(b 4) sum("abc" 3)
  pr twice((\x: x+1) 5) fact(20) fact(5.0)
  f = sq
  pr f(12)
