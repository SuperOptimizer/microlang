# in(x s): a key of a map, an element of a slice or an array, a piece of text
stop = sp("the a of")
@ w sp("the cat of a hat"): ? !in(w stop): pr w
d["x"] = 1
pr in("x" d) in("y" d) in(3 [1 2 3]) in(4 [1 2 3]) in("ell" "hello") in("z" "hello")
v = tab 5 \i: i*i
pr in(16 v) in(15 v)
