import sys
for l in sys.stdin:
    l = l.rstrip("\n")
    print(len(l), l)
