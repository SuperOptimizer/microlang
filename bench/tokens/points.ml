rec P x:f y:f
dist a b = sqrt((a.x-b.x)**2 + (a.y-b.y)**2)
q = P(3 4)
pr dist(P(0 0) q) q
