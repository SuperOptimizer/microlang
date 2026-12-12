# least squares line through points
x = tab 50 \i: i:f
y = x*2.5 + 3 + sin(x)*0.1
mx_ = sum(x)/x.n
my = sum(y)/y.n
b = sum((x - mx_)*(y - my)) / sum((x - mx_)*(x - mx_))
a = my - b*mx_
pr fm(a) fm(b)
r = y - (x*b + a)
pr sqrt(dot(r r)/r.n) < 0.1
