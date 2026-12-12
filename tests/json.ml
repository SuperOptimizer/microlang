# a JSON reader: a tree of J, printed back compact, and a few lookups
use std
rec J k:i n:f s:[]u8 a:[]*J o:[[]u8]*J
s = fm("{\"name\": \"ml\", \"tags\": [\"tiny\", \"fast\", 3, -2.5e1, true, null], \"nest\": {\"x\": [[], {}], \"y\": 7}}")
i = 0
ws() = @ i < s.n && (s[i] == ' ' || s[i] == 10): i += 1
str() =
  i += 1
  a = i
  @ s[i] != '"': i += 1
  i += 1
  s[a..i-1]
val:*J =
  ws
  j:*J = calloc(1 sz(J))
  c = s[i]
  ? c == '{':
    j.k = 5
    i += 1
    ws
    @ s[i] != '}'
      ws
      k = str
      ws
      i += 1
      j.o[k] = val
      ws
      ? s[i] == ',': i += 1
    i += 1
  ? c == '[':
    j.k = 4
    i += 1
    ws
    @ s[i] != ']'
      push &j.a val
      ws
      ? s[i] == ',': i += 1
    i += 1
  ? c == '"':
    j.k = 3
    j.s = str
  ? c == 't' || c == 'f' || c == 'n':
    j.k = ? c == 'n' 0 1
    j.n = c == 't'
    @ i < s.n && s[i] >= 'a' && s[i] <= 'z': i += 1
  ? c == '-' || (c >= '0' && c <= '9'):
    j.k = 2
    a = i
    @ i < s.n && (s[i] == '-' || s[i] == '.' || s[i] == 'e' || (s[i] >= '0' && s[i] <= '9')): i += 1
    j.n = pf(s[a..i])
  j
out j:*J =
  ? j.k == 0: printf "null"
  ? j.k == 1: printf (? j.n "true" "false")
  ? j.k == 2: printf "%g" j.n
  ? j.k == 3: printf "\"%.*s\"" j.s.n:i32 j.s.p
  ? j.k == 4:
    putchar '['
    @ x 0..j.a.n
      ? x: putchar ','
      out j.a[x]
    putchar ']'
  ? j.k == 5:
    kk = ks(j.o)
    sort kk
    putchar '{'
    @ x 0..kk.n
      ? x: putchar ','
      printf "\"%.*s\":" kk[x].n:i32 kk[x].p
      out j.o[kk[x]]
    putchar '}'
r = val
out r
pr ""
pr r.o["tags"].a.n r.o["tags"].a[3].n r.o["nest"].o["y"].n r.o["name"].s
