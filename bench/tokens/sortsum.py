a = sorted((i * 5) % 8 for i in range(8))
print("[" + " ".join(map(str, a)) + "]", sum(a), sum(1 for x in a if x > 3))
