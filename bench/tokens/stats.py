# mean, standard deviation, and the extreme z-scores of the numbers on stdin
import sys, math
v = [float(l) for l in sys.stdin]
m = sum(v) / len(v)
d = [x - m for x in v]
s = math.sqrt(sum(x * x for x in d) / len(v))
z = [x / s for x in d]
print("%g %g %g %g" % (m, s, max(z), min(z)))
