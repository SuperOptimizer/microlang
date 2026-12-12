# wrapping, signed division, shifts, bits, floats: as C prints them
a:u8 = 250
a += 10
b:i8 = 127
b += 1
pr a b
pr -7/2 -7%2 7/-2 7%-2
x:u = 1 << 63
pr x x >> 63 (-8) >> 1 -8:u >> 60
pc v:u =
  c = 0
  @ v
    v &= v-1
    c += 1
  c
pr pc(255) pc(0xffffffffffffffff) pc(0)
f:f32 = 0.1
pr f*3 0.1*3 1e300*1e10 -0.0 1/3.0:f32
pr 7.9:i -7.9:i 3:f/2 (2+3)*4%7
h:u32 = 0xdeadbeef
pr h h*2 (h:u >> 4) ~0:u8
