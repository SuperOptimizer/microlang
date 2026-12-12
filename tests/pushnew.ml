# slices made by their first push &s x
@ i 0..5: push &sq i*i
pr sq sq.n
@ w sp("x yy zzz"): push &ws w
push &ws "four"
pr ws ws.n
rec P x:f y:f
@ i 0..3: push &ps P(i 1)
pr ps
