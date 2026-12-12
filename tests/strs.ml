# text: jn fs rp tr up lo; a *u8 (s) where a []u8 is wanted
use std
w = sp("the quick brown fox")
pr jn(w ", ") jn(w "") jn(w[0..0] "-").n
s = "hello world, hello there"
pr fs(s "world") fs(s "xyz") fs(s "") fs("ab" "abc")
pr rp(s "hello" "bye") rp(s "l" "") rp("" "a" "b").n
pr "[" tr("  \t padded  \n") "]" tr("   ").n
pr up(s) lo("MiXeD 123")
