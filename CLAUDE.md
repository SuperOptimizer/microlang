# microlang: working notes for Claude

microlang (ml) is a front end of mcc (SuperOptimizer/microc): reader -> s-expressions -> checker -> mcc IR. The goal is a
language that is as small and as dense in tokens as it can be, covering the highest to the lowest layers of
abstraction, with Python-like surface syntax over s-expressions.

## Build, test
    make MICROC=<microc checkout with mcc built>   # default ../microc
    (in microc: make && make x64 && sh mkcuda.sh build/stage0/mcc build/stage0   # the CUDA run time the gpu tests link)
    make test MICROC=...                           # tests/run.sh: outputs, --sx round trip, error messages
    MLTARGET=aarch64-linux sh tests/run.sh         # the same for aarch64, under qemu-aarch64(-static); needs microc's
                                                   # sh mklxlibc.sh build/stage0/mcc build/stage0 (tests with '# only x86-64' skipped)
- A new test: tests/NAME.ml; the first run writes tests/NAME.out, which must then be checked by hand.
- An error test: tests/err/NAME.ml, first line `# expect: TEXT`.

## Rules
- Strict C89 (-std=c89 -pedantic -Wall -Wextra -Werror), the style of microc.
- `ml --sx` must read back to itself for every program: the canonical form is plain s-expressions.
- Fix what mcc gets wrong in microc, not around it here.
- Names that clash with mcc's (it is linked in whole): ty_int was one; prefix ours if the link complains.
- Kernels: gen.c gen_device stashes every function's IR, then does what mcc's parse.c ptx_one does. Device atomics
  and barriers are inline PTX (our own asm_stmts table), as mcc's CUDA headers write them.
- Generic functions and lambdas: check.c instance_of makes a copy (node_copy of the definition) per set of
  parameter types; a lambda's type is its own (Ty.lam), its env shared by its copies (Fn.capv).
- Commits end with the session's Co-Authored-By / Claude-Session lines.
- Maps `[K]V` (Ty.map, check.c ty_map): the checker rewrites `d[k]` to `*_mat(&d k)`, `hs` to `_hsb`/`_hsi`, slice
  `==` to `_eqs`, and `@ e d` to a loop over `d.p[0..d.c]` skipping free places; those functions are ml, in the
  prelude (main.c). `has`, `dl`, `top` are in lib/std.ml.
- -g: gen.c node_loc gives each node mcc's location (src_load's base + the byte's offset; gen() sets ir_loc),
  dw_type gives each variable a C type of mcc's (type_init is called for it in main.c); run.sh checks with gdb.
- `as T "tmpl" ops...` (inline asm): gen.c gen_asm makes an AsmStmt (asm_new; dev for kernels, PTX letters as cls)
  and an IF_ASM call; main.c brackets generation with gas_begin/gas_end (mcc's assembler takes the host's text).
- Loops (gen_loop, gen_each) are rotated (test before the body and again at the latch), the shape mcc's vectoriser
  wants. `MLFLAGS=-O0 sh tests/run.sh` runs the suite unoptimised.
- Element-wise slice arithmetic: check.c elementwise() rewrites an expression of + - * ... with a slice in it (ew_of,
  which must not check the operations within: checked, they become slices) to one loop: ew_elem binds each leaf to
  a temporary `_sK`, `_nK` the shortest length; `s op= e` is the loop in place.
  A call of a function of typed parameters with a slice of what one takes (ew_fn, ew_map) maps it the same way.
  `s[I]` (ew_ix) gathers. ty_node writes a Ty back as a type expression (for the `mk` of the result).
- Functions of one name in several files: fn_find takes the one of the file being checked (fn_file, set by check_fn),
  else of a file it uses (ml_deps); such functions are `shared`, their symbols name.file (gen.c fn_sym).
- std is implicit: main.c load() puts (use std) before the program's own file. Macros (macro.c cur_file) and globals
  (glob_in, var_find) are of their file like functions; a library's symbols (file > 1) are name$file. gen_program
  makes only what main reaches.
- check.c map_decl: `d[k] = v` / `op=` with d a new name declares d a map (Var.zero: gen_body clears it at entry).  `push &s x`, s a new name, declares s a []T the same way (chk_list, before chk_call).
- made_var: such variables go to the outermost function (lambdas share it), or are globals after `(gd d)`, which
  main.c script() puts before a top-level statement making d when a function uses d.
- `?` whose condition (after the first) is an assignment, ^, @ or pr is an error: a block under `? c` missing its ':'.
