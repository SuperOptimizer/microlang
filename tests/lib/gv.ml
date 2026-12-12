# a library with a global of its own and a function with a local of the same name as a user's global
k = 5
bump = k += 1
loc x =
  n = x*2
  n+1
