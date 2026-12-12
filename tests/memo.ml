# a script's map, made by its first d[k] = v, used by a function: a global
memo[0] = 0
memo[1] = 1
fib n:i =
  ? has(memo n): ^memo[n]
  memo[n] = fib(n-1) + fib(n-2)
  memo[n]
pr fib(90) memo.n
