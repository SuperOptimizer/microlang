import sys
from collections import defaultdict
s = defaultdict(float)
c = defaultdict(int)
for l in sys.stdin:
    f = l.rstrip("\n").split(",")
    s[f[1]] += float(f[2])
    c[f[1]] += 1
for g in sorted(s):
    print(g, "%g" % (s[g] / c[g]))
