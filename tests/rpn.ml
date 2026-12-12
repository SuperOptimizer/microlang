# a map of function values (lambdas that capture nothing), else blocks, an array of text
use std
ops:[[]u8]fn(i i)i
ops["+"] = \a b: a + b
ops["-"] = \a b: a - b
ops["*"] = \a b: a * b
ops["max"] = \a b: ? a > b a b
ev s =
  st:[]i
  @ w sp(s)
    ? has(ops w):
      b = pop(&st)
      a = pop(&st)
      push &st ops[w](a b)
    :
      push &st pi(w)
  st[0]
@ e ["3 4 + 2 *" "10 2 - 3 max" "1 2 3 4 + + +"]: pr e ev(e)
r:[]u8
@ i 0..3: r = cat(r fm(i " ;"))
pr r
