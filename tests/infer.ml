# what a function returns is inferred from its returns and its last value
grow x:f = ? x<1 x grow(x-1)*2.0
ev n = ? n==0 1 od(n-1)
od n = ? n==0 0 ev(n-1)
hi = pr "hi"
avg a:f32 b:f32 = (a+b)/2
first p:*i32 = p[0]
main =
  pr grow(5.5) ev(10) od(7)
  hi()
  pr
  pr avg(1 2)
  x:[3]i32
  x[0] = 42
  pr first(x)
  ^7
