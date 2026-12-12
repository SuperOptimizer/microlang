# sized integers wrap, untyped numbers take the other side's type, e:T converts
main =
  a:u8 = 250
  a += 10
  pr a
  b:i8 = 127
  b += 1
  pr b
  c:i32 = 1<<30
  c *= 4
  pr c
  d:u64 = 0 - 1
  pr d
  x = 7
  pr x/2 x:f/2 x%3 -x/2
  h:f32 = 1.5
  pr h*2 h:f
  y = 3.75
  pr y:i y:i32*2 -y:i
  pr 1<<40 0xff 0b101 1_000_000
  z:i16 = 40000:i16
  pr z
