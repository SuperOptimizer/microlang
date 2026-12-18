# expect: note: in 'sum', for this call
rec P x:i64 s:[]u8
p:P
q = [p p]
pr sum(q)
