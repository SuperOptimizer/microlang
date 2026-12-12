# a script: statements at the top level are main's body; their variables are main's, unless a function uses them
K = 3
scale x = x*K          # K stays a global
twice n = n*2          # n is twice's parameter: the n below is main's
n = 5
p:*i = malloc 8*n
@ i 0..n: p[i] = scale(i)
t = 0
@ i 0..n..2: t += p[i]
pr twice(n) t p[n-1]
@ i 10..0..-3: pr i
@ c 'a'..'z'+1..5: putchar c
pr
