# 50! in base 10^9 limbs
use std
a:[]i
push &a 1
@ k 2..51
  c = 0
  @ i 0..a.n
    t = a[i]*k + c
    a[i] = t % 1000000000
    c = t / 1000000000
  ? c: push &a c
printf "%ld" a[a.n-1]
@ i a.n-2..-1..-1: printf "%09ld" a[i]
pr ""
