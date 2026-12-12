# use name: another file's definitions, once, found beside the file that uses it
use "lib/geom.ml" "lib/num.ml"
main = pr dist(P(0 0) P(3 4)) sq(5)
