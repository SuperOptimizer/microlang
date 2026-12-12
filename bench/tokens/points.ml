rec P x:f y:f
dist a:P b:P = sqrt((a.x-b.x)*(a.x-b.x) + (a.y-b.y)*(a.y-b.y))
q = P(3 4)
pr dist(P(0 0) q) q
