import math
from dataclasses import dataclass
@dataclass
class P:
    x: float
    y: float
def dist(a, b): return math.sqrt((a.x - b.x) ** 2 + (a.y - b.y) ** 2)
p, q = P(0, 0), P(3, 4)
print("%g {%g %g}" % (dist(p, q), q.x, q.y))
