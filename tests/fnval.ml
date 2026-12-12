# functions as values: f is f's address, fn(T...)R its type, any such value can be called
ext qsort:v base:*u8 n:u64 size:u64 cmp:fn(*u8 *u8)i32
rec Op name:*u8 f:fn(i i)i

add a b = a+b
mul a b = a*b
twice f:fn(i)i x = f(f(x))
inc x = x+1
by:i32 i:*u8 j:*u8 =
  a = *i:*i32
  b = *j:*i32
  ? a<b -1 (? a>b 1 0)
seven = inc(6)

main =
  pr twice(inc 5)
  ops:[2]Op
  ops[0] = Op("add" add)
  ops[1] = Op("mul" &mul)
  @ i 0..2: pr ops[i].name ops[i].f(6 7)
  g:fn(i i)i = add
  pr g(1 2) g==add g==mul
  s = &seven
  pr s()
  v:[6]i32
  @ i 0..6: v[i] = (i*5)%6
  qsort v 6 4 by
  pr v[0] v[1] v[2] v[3] v[4] v[5]
  h:fn(i)i = 0
  ? !h: pr "null"
