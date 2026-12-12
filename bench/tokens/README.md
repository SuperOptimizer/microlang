# Tokens

The same seven programs in ml, C (CUDA C for the kernel) and Python, each printing the same thing (checked by hand:
`ml -r`, `cc`, `python3`, and mcc with mcuda for the kernel). `python3 count.py` (needs `pip install tiktoken`)
counts their tokens with cl100k_base, a public BPE vocabulary standing in for a model's own; comments and blank
lines are left out. The C and Python are written plainly, as one would, not golfed.

| program | ml | C | Python | ml / C | ml / Python |
| --- | ---: | ---: | ---: | ---: | ---: |
| fib | 23 | 52 | 31 | 0.44 | 0.74 |
| sieve | 57 | 108 | 61 | 0.53 | 0.93 |
| points | 56 | 115 | 97 | 0.49 | 0.58 |
| sortsum | 36 | 190 | 50 | 0.19 | 0.72 |
| lines | 23 | 76 | 24 | 0.30 | 0.96 |
| wc | 36 | 279 | 38 | 0.13 | 0.95 |
| kernel | 70 | 158 | - | 0.44 | - |
| all | | | | 0.31 | 0.77 |

Where ml loses tokens still: a declared type costs three or four (`s:*u8`, `a:[8]i`), and the indentation of a block is
a token a line, as Python's is. wc (a word count, the most frequent word) is a map and two
library functions in ml and Python, and a hash table by hand in C.
