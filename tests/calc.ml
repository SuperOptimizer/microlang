# a tokenizer and a recursive-descent calculator
use std
s = cs("2*(3+4) - 10/(1+1) + 7*7")
i = 0
sk() = @ i < s.n && s[i] == ' ': i += 1
num =
  sk
  ? s[i] == '(':
    i += 1
    v = ex
    sk
    i += 1
    ^v
  v = 0
  @ i < s.n && s[i] >= '0' && s[i] <= '9'
    v = v*10 + s[i] - '0'
    i += 1
  v
term =
  v = num
  sk
  @ i < s.n && (s[i] == '*' || s[i] == '/')
    o = s[i]
    i += 1
    b = num
    v = ? o == '*' v*b v/b
    sk
  v
ex =
  v = term
  sk
  @ i < s.n && (s[i] == '+' || s[i] == '-')
    o = s[i]
    i += 1
    b = term
    v = ? o == '+' v+b v-b
    sk
  v
pr ex
