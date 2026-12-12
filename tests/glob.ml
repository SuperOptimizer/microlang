# globals, ext, float functions, sz, functions defined after use
count = 0
scale:f32 = 2.5
buf:[16]u8
name = "ml"
ext labs:i64 x:i64

bump = count += 1

hyp a:f b:f = sqrt(a*a + b*b)

main =
  bump()
  bump()
  pr count scale name
  @ i 0..3: buf[i] = 'a'+i
  pr buf
  pr hyp(3 4) labs(-7) sz(i32) sz([4]f) sz(*u8)
  pr half(9.0) twice(21)

half x:f = x/2
twice x = x*2
