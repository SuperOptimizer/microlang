# expect: an operand of as is an integer or a pointer
x = 2.5
pr as(i "mov %1, %0" x)
