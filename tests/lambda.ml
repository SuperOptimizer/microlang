# lambdas: \params: body is (fn (params) body), a function with no name and no variables but its own
ext qsort:v base:*u8 n:u64 size:u64 cmp:fn(*u8 *u8)i32
mac sq x = x*x

map p:*i n f:fn(i)i = @ i 0..n: p[i] = f(p[i])
fold p:*i n acc f:fn(i i)i =
  @ i 0..n: acc = f(acc p[i])
  acc

main =
  a:[5]i
  @ i 0..5: a[i] = i+1
  map a 5 \x: sq(x)+1
  pr a[0] a[4] fold(a 5 0 \s x: s+x) fold(a 5 1 (\s x: s*x))
  v:[5]f32
  @ i 0..5: v[i] = (i*3%5):f32/2
  qsort v 5 4 \p:*u8 q:*u8: (*p:*f32 > *q:*f32):i32 - (*p:*f32 < *q:*f32):i32
  pr v[0] v[1] v[2] v[3] v[4]
  k = (\x:f: x/4)(3)
  pr k
