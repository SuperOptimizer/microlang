# expect: a map's key is a number, a pointer or a slice, not P
rec P x:i y:i
d:[P]i
pr d.n
