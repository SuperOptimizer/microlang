# lambdas that outlive the function that made them: what they capture is boxed in the heap
ctr s =
  c = s
  \: c += 1
a = ctr(0)
b = ctr(100)
a()
a()
b()
pr a() b()
adder n = \x: \y: x + y + n
f = adder(1)
g = f(10)
pr g(100) adder(2)(20)(200)
cmp f g = \x: f(g(x))
h = cmp((\x: x*2) (\x: x+3))
pr h(4)
mk3 =
  t = 5
  k = \: t * 3
  t = 7
  k
pr mk3()()
k = ctr(10)
tick() = k()
tick
pr tick
