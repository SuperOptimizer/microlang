# microlang

A small language with a dense surface syntax: Python-like on the surface, s-expressions underneath. It is meant to
span the highest and lowest layers of abstraction in one language. `ml` is a front end of
[mcc](https://github.com/SuperOptimizer/microc): it reads microlang, checks it, and writes mcc's SSA IR. From there,
mcc's optimiser, x86-64 code generator, object writer and linker take over.

    fib n = ? n<2 n fib(n-1)+fib(n-2)
    main = pr fib(30)

    $ ml -r fib.ml
    832040
    $ ml --sx fib.ml
    (fn fib (n) (? (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))
    (fn main () (pr (fib 30)))

`fib` compiles to 15 instructions, with one of the two recursive calls turned into a loop by mcc.

## Building

    make MICROC=path/to/microc     # a checkout of SuperOptimizer/microc with `make` run in it
    make test MICROC=...

`MICROC` defaults to `../microc`. `ml` links mcc's sources (all but its `main.c`) and calls that tree's
`build/stage0/mcc` to link programs. `ML_MCC=path` in the environment names another mcc. Target: x86-64 Linux, or
aarch64 Linux with `--target=aarch64-linux` (mcc's own C library for it: `sh mklxlibc.sh build/stage0/mcc build/stage0`
in microc; `-r` runs the program under qemu-aarch64 on an x86-64 machine; the tests pass so, `MLTARGET=aarch64-linux
sh tests/run.sh`, but for asm and kernels). `--target=arm64-macos` writes Mach-O; mcc's macOS C library has no
`malloc_usable_size` or `open_memstream` yet, so only a program without `push` and `fm` links there (untested).
Programs with kernels link mcc's CUDA run time from beside that mcc; build it in the microc tree with
`make x64 && sh mkcuda.sh build/stage0/mcc build/stage0`. Its CPU half (mcuda) runs the PTX without a GPU.

    ml prog.ml [-o prog]     compile and link (a.out)
    ml -r prog.ml [args]     compile, run, exit with its status
    ml -c prog.ml [-o x.o]   an object file, to link with C
    ml --sx prog.ml          the program as s-expressions
    ml --ex prog.ml          ... with its macros expanded
    ml --ir prog.ml          mcc's IR of each function, optimised
    ml --ptx k.ptx prog.ml   also the kernels' PTX, as text
    ml -O0 | -O1 | -O2       as mcc's
    ml -g prog.ml            DWARF: gdb's breakpoints, backtraces and variables by ml's lines and names
    ml --target=aarch64-linux prog.ml   for aarch64 Linux (arm64-macos: Mach-O)

## One syntax, two spellings

Every program is a list of s-expressions. The surface syntax is a shorthand for them, and plain s-expressions are
valid surface syntax too: `ml --sx` prints the canonical form, which reads back as the same program
(`make test` checks this for every test). These three definitions are the same:

    fib n = ? n<2 n fib(n-1)+fib(n-2)

    fib n =
      ? n < 2
        n
        fib(n - 1) + fib(n - 2)

    (fn fib (n) (? (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))

The reader's rules:

| Written | Read as |
| --- | --- |
| `f a b` (a line) | `(f a b)`; a line of one element is that element |
| lines indented under a line | more elements of its list |
| a line ending in `:` | its indented lines become one element, `(do ...)` |
| a line starting with `:` | adds to the list the line before it filled (else, elif) |
| `:` inside a line | the rest of the line is one element: `? c: f x` is `(? c (f x))` |
| `n-1`, `a*b+c` (no spaces) | infix, by precedence: `(+ (* a b) c)` |
| `a + b` (spaces) | the same: an operator joins its neighbours, `f a + 1` is `(f (+ a 1))` |
| `x = f a b` | assignment operators split the whole line: `(= x (f a b))` |
| `+ a b` (operator first) | prefix: `(+ a b)` |
| `f(a b)` | `(f a b)`; commas are spaces; `f(? c a b)` is `(f (? c a b))` |
| `a[i]` | `([] a i)` |
| `e:T` | `(: e T)`: a declaration or a conversion |
| `-x`, `!x`, `~x`, `*p`, `&x` | prefix operators, written against their operand |
| `^e` | `(^ e)`: return |
| `(...)` | a list, read with the same rules; `(a+b)` is what it holds, `(f)` a call |
| `# ...` | a comment |

Precedence, lowest first: `= += -= *= /= %= &= |= ^= <<= >>=` (right to left), `||`, `&&`,
`== != < <= > >=`, `..`, `|`, `^`, `&`, `<< >>`, `+ -`, `* / %`, `**` (right to left), then prefix operators, then `f(..)`, `a[..]`,
`.x` and `:T`.

## The language

**Scripts.** A file without a `main` whose top level has statements is a script: they are `main`'s body, in
order, and their variables are `main`'s (`name = expr` there is an assignment, not a function: `name() = expr`
and `name =` over an indented block are functions of no parameters), unless a function of the file uses one; then it is a global, given its value where the statement stands (`(gl name expr)`).

    n = 100000
    s = mk u8 n
    c = 0
    @ i 2..n
      ? s[i]: co
      c += 1
      @ j i*i..n..i: s[j] = 1
    pr c

On the same programs ml takes about 0.24 of C's tokens and 0.61 of Python's (`bench/tokens`).

**Top level.** `name params = body` defines a function, `name = constant` a global, `name:T` a zero global,
`rec Name field:T ...` a record, `mac name params = template` a macro, `use name` (or `use "path"`) the
definitions of `name.ml` beside the file (each file once), `ext name:T params` declares a C function. A function's body is the rest of its line or the lines indented under
it. A parameter without a type is generic: each set of argument types a function is called with gets its own
copy, checked and compiled for them (`sq x = x*x` squares an `i64`, an `f32`, a `u8`; `len v = sqrt(v.x*v.x+v.y*v.y)`
takes any record with `x` and `y`). Its `i64` copy is the function itself, its value when taken as a value. The return type is inferred from the returns and the last
value, or written as `name:T params = ...`. `main` returns `i32` (0 unless `^n`).

**Types.** `i8 i16 i32 i64 u8 u16 u32 u64 f32 f64`, with `i` = `i64`, `u` = `u64`, `f` = `f64`, `b` = `u8`,
`v` = nothing. `*T` is a pointer, `[N]T` an array, `[]T` a slice, `[K]V` a map, a record's name a record. Integer and float literals have no type of their own: they take
the type of the other operand, so `x:u8 + 1` is a `u8` (`i64` / `f64` when nothing else decides). Comparisons give
`i32`. Narrow integers wrap. `e:T` converts. Pointers convert to and from integers and other pointers without
ceremony.

**Variables.** A variable is declared by its first assignment (`x = 5`) or by its type (`x:i32`, which starts at 0;
`x:u8 = 250`). It lives for the whole function, as in Python; a later `@ x s` may make a loop's `x` again with
another type. A function sees the globals of its own file and of the files that file uses, not of the files
that use it: a library's `i` or `n` is its own local whatever globals the program has, while a program reads and
sets std's `eof`. Functions are found the same way: a program may define its own `push` or `sum`; its
calls are of its own, std's of std's. A new variable may take a library function's name (`all`, `top`), however
it is made (`x = ...`, `push &x v`, `x[k] = v`).

**Forms.**

| Form | Meaning |
| --- | --- |
| `? c a b`, `? c1 a c2 b e` | if / elif / else; a value when there is an else |
| `@ c body...` | while |
| `@ i a..b body...`, `@ i a..b..s` | for i from a up to b-1 (by s; a step below 0 counts down, while i > b) |
| `@ x s body...` | for each element of an array or slice, each entry of a map (x new, or s plainly one) |
| `br`, `co` | break, continue |
| `^e`, `^` | return |
| `pr a b ...` | print, space-separated, newline; a format from the types (`%s` for `*u8`) |
| `fm a b ...` | what `pr` would print, joined (no spaces between, no newline), as a new `[]u8`: `fm(k ":" v)` |
| `mk T n` | a new `[]T` of n, cleared (calloc) |
| `as T "tmpl" e...` | inline assembly (x86-64 AT&T; PTX in a kernel): result `%0` (T `v`: none), operands `%1`...; `e:rax`, `T:rax` pin a register, `"~rcx"` clobbers: `as(i:rax "syscall" 1:rax 1:rdi s:rsi n:rdx "~rcx" "~r11")` |
| `[a b c]` | an array of them, `(ar a b c)` (`@ d [1 -1 w -w]`, `[[1 0] [0 1]]`); it becomes a slice where one is wanted, and `a = b` copies an array |
| `sz(T)`, `sz(e)` | size in bytes, of a type or of an expression's type (e not evaluated) |
| `in(x s)` | 1 if x is a key of the map s, an element of the slice or array s, or a piece of the text s; else 0 |
| `[a b c] = e` | e once, then a, b, c given its first elements (a slice, an array) or its fields in order (a record); `_` skips one: `[k v] = sc(l ':')`, `[x y] = [y x]`; in a function also `a b = e` |
| `do a b ...` | sequence; its value is the last |
| `*p`, `&x`, `p[i]`, `p+n`, `p-q` | memory, scaled as in C |
| `&& \|\| !` | short-circuit logic |
| `a**k` | a power: k a whole number 1..8 is a's type, a multiplied (a evaluated once); else `pow`, an `f64` (`-x**2` is `(-x)**2`) |

A bare name of a zero-parameter function is a call (`hi` is `hi()`), as are `br`, `co`, `^`, `pr`.

**Records.** `rec V x:f y:f` lays out fields as C would. `V(1 2)` makes one (fields left out are 0), `v.x`
reads and writes a field, through a pointer too (`p.x` for `p:*V`), `w = v` copies. `+ - * / %` of records of
numbers work field by field, a number standing for every field: `(a + b)/2`, `p += V(0 0 1)`; so do slices of
them, element by element (`ps += vs*dt`), and std's `sum(ps)/ps.n` is their centroid (where a `?`'s values are a
record and `0`, the `0` is the record of zeros). Records are passed by
address (the callee copies) and returned through a hidden first argument, so they do not cross into C by value.
`pr` prints one as `{1 2}`.

    rec N v:i next:*N
    push l:*N v =
      n:*N = malloc sz(N)
      n.v = v
      n.next = l
      n

**Macros.** `mac name params = template` rewrites s-expressions before anything is checked; `ml --ex` shows the
program after it. Arguments are substituted as they are (as in C, one used twice is evaluated twice). The last
parameter may be `rest...`, which takes the remaining arguments and is spliced into the list where `rest` stands.
Names in the template that end in `_` are new at each expansion, so temporaries do not collide.

    mac swap a b =
      t_ = a
      a = b
      b = t_
    mac unless c body... = ? !c (do body)
    mac each i n body... = @ i 0..n body

**Slices.** `[]T` is `{p:*T n:i64}`: `a[lo..hi]` slices an array, a pointer or a slice (`a[lo..]` to its end, `a[..hi]`
from 0; of a slice or an array a literal below 0 counts from the end: `s[-1]`, `s[1..-1]`), `a[]` is all of an array,
`s[i]` indexes, `s.n` and `s.p` are its length and pointer (an array's `a.n` is its length, a constant). An array passed or assigned where a slice is wanted
becomes a slice of all of it. `pr` prints a slice or an array as `[1 2 3]`, and a `[]u8` as its text. There are
no bounds checks, but with `-g` an index of a slice or an array is checked: out of it, the program prints
`file:line:col: index i is not below n` and aborts (in a debugger, it stops there). `==`, `!=`, `<` ... of slices and arrays compare what they hold, element by element (`<` puts
the shorter first): `w == "the"`, `sort` of a `[][]u8`. A string literal is a `[N]u8`, so a slice where one is
wanted, and a `*u8` to C; a variable given one (`s = "hi"`) is a `[]u8`. A `[]u8` goes to C as its `*u8` (a
literal's bytes end in a 0; others' need not), and a `*u8` (a C string) becomes a `[]u8` where one is wanted, as
long as `strlen` says. A literal's bytes cannot be changed. `hs x` hashes a number or what a slice holds (a `u64`).

Text joins with `+`: `a + ", " + b` is a new `[]u8` (and `s += t` makes s that), as `cat` would. Otherwise `+ - * / % & | ^ << >>`
with a slice or an array (of numbers) on either side work element by element (an array as a slice of all of it; `&a` is
still its address), a number on the other side
standing for each element: `a*b + 1` is a new slice (`mk`, of the shorter's length), `-s` is `0 - s`, and `s += t`,
`s *= 2` ... change `s` in place. A slice of slices (a matrix, `tab 3 \i: tab(4 \j: i+j)`) is done row by row, its
elements paired by their first index (`m + v` adds v[i] to row i). A whole expression is one loop, as one would write it (so mcc vectorises it),
its numbers evaluated once: `(a*b + c) / 2` makes one slice, `s += t*k` none; `sum(a*b)` is a dot product. `sum` of
integers smaller than 64 bits adds them up in an `i64`. Bytes of one type are another's through a pointer:
`(b.p:*u16)[0..b.n/2]` (`rf` a file of `u16`s, `wf` writes any slice's bytes).
A function whose parameters are all typed, called with a slice of what a parameter takes, is called for each
element, into a new slice, the same way: `sqrt(v)`, `pf(ls)` (the numbers on stdin's lines), `cl(a*3 a 20)`
(slices side by side, numbers for every element), `exp(v - mx(v))`. `s[I]`, I a slice or an array of indices, is a new slice of
the elements of s at them (`xs[fl(ix \i: lab[i] == j)]`, `w[[2 0]]`). An array is taken whole as an index or an
argument mapped. An array takes part as `a[]` (`a + 1` of an array is still an address).

    sum s:[]i =
      t = 0
      @ x s: t += x
      t
    pr sum(a) sum(a[2..5]) "hello world"[0..5]

**Maps.** `[K]V` maps keys `K` (a number, a pointer or a slice) to values `V`; a variable of one starts empty.
`d[k]` is k's value as a place (`d[k] += 1`), made, zeroed, when k is not there. A new name's first `d[k] = v` or `d[k] += v`
makes `d` a map of k's type to v's (a string: `[]u8`), empty where the function begins: `@ w sp(rda): c[w] += 1`.
`push &d[k] x` makes a map of slices (adjacency lists: `@ e es: push &g[e[0]] e[1]`). Made so in a lambda, it is the function's around it; at a script's top level, used by a function, a global
(`(gd d)` says so in the s-expressions). `d.n` is how many keys there are;
`@ e d` visits the entries (copies; `e.k`, `e.v`) in no set order; `pr` prints `{k:v k:v}`. With std:
`has d k` asks without making k, `dl &d k` takes it out, `top d` is the entry of greatest value. A map is a hash
table, open addressing with linear probing (`lib/std.ml` and the prelude in `src/main.c` hold its code, in ml).

    @ w sp(rda): c[w] += 1
    t = top(c)
    pr c.n t.k t.v

**Functions as values.** `fn(T...)R` is the type of a function. A function's bare name (when it has parameters)
or `&f` is its address; anything of a function type can be called, `f(x)`. Function values convert to and from
pointers and integers, so C's callbacks take them.

**Lambdas.** `\x y: body` is `(fn (x y) body)`. Each lambda is a type of its own, and generic as a function is: a
call of it is a direct call of its copy for the arguments' types (so `each f \x: t += x` adds `f32`s as `f32`s,
and the call can be put in line). It sees the variables of the function around it, by reference. A lambda a
function returns, or a global holds, outlives the function that made it: the variables it uses are then kept in
the heap, a set per call of it (the `ctr` of tests/escape.ml makes counters of their own); passing one down
costs nothing, as before. One kept some other way (in a record through a pointer) is not seen. Given where a
function's address is wanted (`f:fn(i)i`, C's `qsort`), it is its copy for those parameters, and then it must use none of the
variables around it. A lambda ends its line or its parenthesised group.

    map p:*i n f:fn(i)i = @ i 0..n: p[i] = f(p[i])
    map a 5 \x: x*x+1
    t = 0
    each a 5 \x: t += x          # each p n f = @ i 0..n: f(p[i])
    qsort v 5 4 \p:*u8 q:*u8: (*p:*f32 > *q:*f32):i32 - (*p:*f32 < *q:*f32):i32

**GPU.** `gpu name params = body` is a kernel: it is compiled to PTX by mcc's back end and embedded in the
program. `go k grid block args...` launches `grid` blocks of `block` threads; either may be a shape, `(x y)` or
`(x y z)` (`go mm (g g) (16 16) a b c n`). In a kernel, `tx ty tz`, `bx by bz`,
`dx dy dz` and `gx gy gz` are CUDA's threadIdx, blockIdx, blockDim and gridDim, and `ix iy iz` the thread's
place in the whole grid (`bx*dx+tx`). `sh s:[256]f32` is memory shared by the block, `sync` waits for the
block's threads (on the host: for the device), `xadd p v` adds atomically (integers and floats) and gives what was
there, on host or device. `gm T n` is a `*T` to n of them, cleared, that host and device share (`gm n`: n bytes). A kernel's untyped
parameters take the types of each launch's arguments, as a generic function's do (an array is its address). Ordinary functions called from a kernel are
compiled for the device too.

    gpu red p:*f32 n:i32 out:*f32 =
      sh s:[256]f32
      s[tx] = ? ix<n p[ix] 0
      sync
      k = dx/2
      @ k > 0
        ? tx < k: s[tx] += s[tx+k]
        sync
        k >>= 1
      ? tx == 0: out[bx] = s[0]
    ...
      go red (n+255)/256 256 p n out
      sync

**The library.** std (`lib/std.ml`, or `ML_LIB`) is used by every program, as if it began with `use std` (only what
is called is compiled; a program's own definitions of its names are the program's): `each s f`, `map s f` (in place), `fold s acc f`, `sum`,
`mn`, `mx`, `cnt s f`, `any s f`, `all s f`, `find s v` (an index or -1), `fill s v`, `iota`, `rev`, `sort`, `sb s f` (stable, by a key: `sb s \x: -x.v`), `tab n f` (a new slice of f(0) .. f(n-1)),
`mp s f` (a new slice of f(x) for each x), `fl s f` (a new slice of the x for which f(x)), `dot a b`, and of
matrices (slices of rows) `tp m` (transposed) and `mm a b` (the product), and the
macro `sw a b`. They take slices; an array given to an untyped parameter is a slice of all of it. `push &s v` and
`pop(&s)` grow and shrink a slice (start with `s:[]T`, or push to a new name: `@ w ws: push &ls w.n` makes `ls` a
`[]i`), any slice of memory from malloc (`mk`, `tab`, `fm` ...; not of an array or a literal): when its block
has no room it is made twice as long. `sum` of an element-wise expression makes no slice: `sum(a*b)` is one loop. `rdi`, `rdf` read a
number from stdin, `rdw` a word, `rdc` a byte (-1 at the end), `rdl` a line as a new `[]u8`, `rda` all of stdin, `ls`
its lines (`@ l ls: ...`); `eof` is 1 once input ran out. They read through std's own buffer (`read(0)`), so a
program uses them, not `getchar` or `scanf`, as it would mix them. `rf p` is the bytes of the file p, a new `[]u8`;
`wf p s` writes s to the file p (1 when it went); `cz s` is s with a 0 after it for C (`remove cz(p).p`). Text is `[]u8`: `cs p` makes one of a C string, `sp s` splits it at blanks and `sc s c` at
each `c` (slices of it), `pi s` and `pf s` read the number it begins with, `eq a b` and `cat a b` compare and join
any two slices. `has`, `dl`, `ks` (the keys, a new slice), `top` are for maps.

    main =
      a:[8]i
      iota a
      map a \x: (x*5)%8
      sort a
      pr a sum(a) cnt(a \x: x > 3)

**C.** `ext` declares any C function; `printf puts putchar getchar malloc calloc realloc free memcpy memset memcmp
strlen strcmp atoi atol exit abs sqrt sin cos exp log pow fabs floor` are already declared, and a program's own
`ext` of the same name replaces those. A call of an undeclared function is a call of C's that returns an `i32`, as
in C89. Programs are linked with the C library and `-lm`; when linking finds no such function, the error is at the
call, with the nearest name ml knows (`'summ' is not defined: 'sum'?`).

## Example

    # primes below 100000
    main =
      n = 100000
      s:*u8 = calloc n 1
      c = 0
      @ i 2..n
        ? s[i]: co
        c += 1
        j = i*i
        @ j<n
          s[j] = 1
          j += i
      pr c

More are in `tests/`.

## How it is put together

    source -> reader (src/read.c) -> s-expressions -> macros (src/macro.c) -> checker (src/check.c) -> typed nodes
           -> generator (src/gen.c) -> mcc SSA IR -> mcc: opt_run, x64_gen, elf_write_obj -> mcc links

| File | Role |
| --- | --- |
| `src/read.c` | the surface syntax: indentation, infix chains, terms, to nodes |
| `src/sx.c` | nodes, diagnostics, the canonical s-expression printer |
| `src/macro.c` | macros: templates substituted, rest arguments spliced, names of their own |
| `src/check.c` | types, names, declarations by assignment, inference of return types (recursion included) |
| `src/gen.c` | IR: every variable a stack slot (mcc promotes them to SSA), control flow, calls, globals |
| `src/main.c` | the driver, the C prelude, the few option globals of mcc's driver |

## Not there yet

Macros that run code at compile time, and arm64 targets. Nothing frees what `mk`, `push`, maps and element-wise
expressions allocate (there is no collector; `free(s.p)` by hand).
