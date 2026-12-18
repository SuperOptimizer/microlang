# [a b] = e: the elements of a slice or an array, the fields of a record
rec P x:f y:f
[k v] = sc("key:value" ':')
pr k v
[x y] = P(3 4)
pr x y
[a _ c] = [1 2 3]
pr a c
f s =
  n m = sp(s)
  m + "/" + n
pr f("hello world")
[x y] = [y x]
pr x y
