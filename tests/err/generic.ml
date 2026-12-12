# expect: '.x' of i64, which is not a record
len2 v = v.x*v.x
main = pr len2(3)
