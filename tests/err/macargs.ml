# expect: macro 'sq' takes 1 argument, not 2
mac sq x = x*x
main = pr sq(1 2)
