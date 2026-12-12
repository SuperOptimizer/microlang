# the classic, three ways of writing the same s-expression
fib n = ? n<2 n fib(n-1)+fib(n-2)

fib2 n =
  ? n < 2
    n
    fib2(n - 1) + fib2(n - 2)

(fn fib3 (n) (? (< n 2) n (+ (fib3 (- n 1)) (fib3 (- n 2)))))

main =
  pr fib(30) fib2(20) fib3(10)
