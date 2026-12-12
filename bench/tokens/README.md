# Tokens

The same six programs in ml, C (CUDA C for the kernel) and Python, each printing the same thing (checked by hand:
`ml -r`, `cc`, `python3`, and mcc with mcuda for the kernel). `python3 count.py` (needs `pip install tiktoken`)
counts their tokens with cl100k_base, a public BPE vocabulary standing in for a model's own; comments and blank
lines are left out. The C and Python are written plainly, as one would, not golfed.

| program | ml | C | Python | ml / C | ml / Python |
| --- | ---: | ---: | ---: | ---: | ---: |
| fib | 23 | 52 | 31 | 0.44 | 0.74 |
| sieve | 60 | 108 | 61 | 0.56 | 0.98 |
| points | 56 | 115 | 97 | 0.49 | 0.58 |
| sortsum | 36 | 190 | 50 | 0.19 | 0.72 |
| lines | 23 | 76 | 24 | 0.30 | 0.96 |
| kernel | 78 | 158 | - | 0.49 | - |
| all | | | | 0.39 | 0.75 |

Where ml loses tokens still: a declared type costs three or four (`s:*u8`, `a:[8]i`), and the indentation of a block is
a token a line, as Python's is.
