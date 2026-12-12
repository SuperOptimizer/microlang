rec T k:i l:*T r:*T
ins:*T t:*T k:i =
  ? !t:
    n:*T = calloc 1 sz(T)
    n.k = k
    ^n
  ? k < t.k: t.l = ins(t.l k)
  : t.r = ins(t.r k)
  t
walk t:*T f =
  ? t:
    walk t.l f
    f(t.k)
    walk t.r f
h t:*T = ? t 1 + mx([h(t.l) h(t.r)]) 0
t:*T = 0
@ k [50 30 70 20 40 60 80 35]: t = ins(t k)
walk t \k: push &o k
pr o h(t)
