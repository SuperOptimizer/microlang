# string literals are [N]u8: slices where one is wanted, by content in == and <
use std
t:[]u8 = "hey"
pr t t.n "ab" == "ab" "b" > "a"
@ c "hi": pr c
pr cat("ab" "cd") eq("x" "x")
puts "c ok"
printf "%s %d\n" "fmt" 3
w = sp("a b  c")
pr w
