# text: fm, cs, eq, cat
use std
main =
  n = 42
  s = fm("n = " n " half " n/2.0 " " cs("ok"))
  pr s s.n
  t = cat(s fm(", and " 7:u8))
  pr t eq(t s) eq(cs("ab") fm("a " "b")) eq(fm("ab") cat(cs("a") cs("b")))
  a:[3]i
  iota a
  b = cat(a a)
  pr b sum(b)
  @ i 0..3
    w = fm("line " i)
    pr w
