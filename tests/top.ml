# the 5 commonest words of stdin, case folded, punctuation dropped
@ w sp(rda)
  w = lo(fl(w \c: c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z'))
  ? w.n: c[w] += 1
k = ks(c)
sb k \x: -c[x]
@ i 0..(? k.n < 5 k.n 5): pr k[i] c[k[i]]
