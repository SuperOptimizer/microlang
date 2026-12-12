use std
s:[]u8
@ i 1..6
  @ c fm(i " sq " i*i " ;"): push &s c
pr s s.n
w = sp(s)
pr w.n w[2]
fs:[]f
@ x [1.5 2.5]: push &fs x*2
pr fs
