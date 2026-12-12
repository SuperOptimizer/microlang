# Tokens of the same programs in ml, C (CUDA C for the kernel) and Python, by tiktoken's cl100k_base (a public BPE
# vocabulary, standing in for a model's tokenizer). Comments and blank lines are not counted. python3 count.py
import os, re, sys
import tiktoken
enc = tiktoken.get_encoding("cl100k_base")
here = os.path.dirname(os.path.abspath(__file__))
def strip(path):
    s = open(path).read()
    if path.endswith((".c", ".cu")):
        s = re.sub(r"/\*.*?\*/", "", s, flags=re.S)
        s = re.sub(r"//[^\n]*", "", s)
    else:
        s = "\n".join(l for l in s.split("\n") if not l.lstrip().startswith("#"))
    return "\n".join(l.rstrip() for l in s.split("\n") if l.strip())
rows, tot = [], {"ml": 0, "c": 0, "py": 0}
for t in ["fib", "sieve", "points", "sortsum", "lines", "wc", "csv", "stats", "kernel"]:
    r = {}
    for k, ext in [("ml", ".ml"), ("c", ".cu" if t == "kernel" else ".c"), ("py", ".py")]:
        p = os.path.join(here, t + ext)
        r[k] = len(enc.encode(strip(p))) if os.path.exists(p) else None
    rows.append((t, r))
print("| program | ml | C | Python | ml / C | ml / Python |")
print("| --- | ---: | ---: | ---: | ---: | ---: |")
both = {"c": [0, 0], "py": [0, 0]}
for t, r in rows:
    f = lambda k: "%.2f" % (r["ml"] / r[k]) if r[k] else "-"
    print("| %s | %d | %d | %s | %s | %s |" % (t, r["ml"], r["c"], r["py"] if r["py"] else "-", f("c"), f("py")))
    for k in both:
        if r[k]:
            both[k][0] += r["ml"]
            both[k][1] += r[k]
print("| all | | | | %.2f | %.2f |" % (both["c"][0] / both["c"][1], both["py"][0] / both["py"][1]))
