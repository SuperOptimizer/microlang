# files: wf writes, rf reads back (and of a file that is not there: empty, eof 1); rdw, rdc on stdin
p = fm("/tmp/ml_files_" getpid() ".txt")
pr wf(p "one\ntwo\n")
s = rf(p)
pr s.n sc(tr(s) 10)
remove cz(p).p
pr rf(p).n eof
eof = 0
pr rdw rdw rdc rdi rdl
pr rdw eof
