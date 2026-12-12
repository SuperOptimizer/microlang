# push onto slices from mk, tab and fm (their blocks' real room); sz of a variable named v
s = mk i 5
@ i 0..100: push &s i
t = tab 3 \i: i
@ i 0..50: push &t i
f = fm("ab")
push &f 99:u8
pr s.n sum(s) t.n sum(t) f
g n f =
  ? 0: v = f(0)
  sz(v) * n
pr g(3 \i: i*2)
