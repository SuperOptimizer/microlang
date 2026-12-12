import sys
from collections import Counter
c = Counter(sys.stdin.read().split())
w, n = c.most_common(1)[0]
print(len(c), w, n)
