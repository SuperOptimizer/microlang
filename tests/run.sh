#!/bin/sh
# The tests: each tests/NAME.ml is compiled and run (its stdin tests/NAME.in, if there is one), its output (and "exit=N" when not 0) compared with tests/NAME.out;
# MLFLAGS (e.g. -O0) are passed to each compile. Its s-expressions (ml --sx) must read back to themselves and compile to a program with the same output. Each
# tests/err/NAME.ml must fail with the message its first line names (# expect: TEXT).
# MLTARGET (aarch64-linux): the tests compiled for it and run under qemu, but those with a line '# only x86-64'.
ML=${1:-build/ml}
case $ML in /*) ;; *) ML=$(pwd)/$ML ;; esac
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
pass=0
fail=0
bad() { echo "FAIL $1: $2"; fail=$((fail + 1)); }
RUN=
if [ -n "$MLTARGET" ]; then
    MLFLAGS="$MLFLAGS --target=$MLTARGET"
    case $MLTARGET in aarch64*|arm64*) RUN=$(command -v qemu-aarch64-static || echo qemu-aarch64) ;; esac
fi
for f in tests/*.ml; do
    n=$(basename "$f" .ml)
    [ -n "$MLTARGET" ] && grep -q '^# only x86-64' "$f" && continue
    out=$T/$n.out
    "$ML" $MLFLAGS "$f" -o "$T/$n" 2> "$T/$n.err" || { bad "$n" "does not compile: $(head -1 "$T/$n.err")"; continue; }
    in=/dev/null
    [ -f "tests/$n.in" ] && in="tests/$n.in"
    $RUN "$T/$n" < "$in" > "$out" 2>&1
    st=$?
    [ $st -eq 0 ] || echo "exit=$st" >> "$out"
    if [ -f "tests/$n.out" ] && ! cmp -s "$out" "tests/$n.out"; then
        bad "$n" "output differs"
        diff "tests/$n.out" "$out" | head -10
        continue
    fi
    [ -f "tests/$n.out" ] || { cp "$out" "tests/$n.out"; echo "new  tests/$n.out"; }
    "$ML" --sx "$f" > "$T/$n.sx" && "$ML" --sx "$T/$n.sx" > "$T/$n.sx2" || { bad "$n" "--sx fails"; continue; }
    cmp -s "$T/$n.sx" "$T/$n.sx2" || { bad "$n" "--sx does not read back to itself"; continue; }
    cp "$T/$n.sx" "tests/.$n.sx.ml" # (beside the test: what it uses is found from there)
    "$ML" $MLFLAGS "tests/.$n.sx.ml" -o "$T/$n.x" && $RUN "$T/$n.x" < "$in" > "$T/$n.xout" 2>&1
    st=$?
    [ $st -eq 0 ] || echo "exit=$st" >> "$T/$n.xout"
    rm -f "tests/.$n.sx.ml"
    cmp -s "$T/$n.xout" "$out" || { bad "$n" "the s-expressions compile to a program that prints something else"; continue; }
    pass=$((pass + 1))
done
for f in tests/err/*.ml; do
    n=err/$(basename "$f" .ml)
    want=$(sed -n '1s/^# expect: //p' "$f")
    if "$ML" "$f" -o "$T/e" 2> "$T/e.err"; then
        bad "$n" "compiles, expected: $want"
    elif ! grep -qF "$want" "$T/e.err"; then
        bad "$n" "expected '$want', got: $(head -1 "$T/e.err")"
    else
        pass=$((pass + 1))
    fi
done
[ -n "$MLTARGET" ] && { echo "$pass passed, $fail failed"; [ $fail -eq 0 ]; exit; }
# -g: line tables and variables, checked with gdb where there is one
if command -v gdb > /dev/null 2>&1; then
    if "$ML" -g -O0 tests/dbg/crash.ml -o "$T/crash" &&
        gdb -q -batch -ex run -ex bt -ex "p t" "$T/crash" > "$T/gdb.out" 2>&1 &&
        grep -q "sum (p=0x0) at tests/dbg/crash.ml:6" "$T/gdb.out" && grep -q "main () at tests/dbg/crash.ml:12" "$T/gdb.out" &&
        grep -q '^\$1 = ' "$T/gdb.out"; then
        pass=$((pass + 1))
    else
        bad dbg/crash "gdb does not see ml's lines and variables: $(tail -3 "$T/gdb.out" | tr '\n' ' ')"
    fi
fi
# -g: an index out of its slice or array is reported where it is, and the program stops
if "$ML" -g tests/dbg/oob.ml -o "$T/oob" && ! "$T/oob" > "$T/oob.out" 2>&1 &&
    grep -q "^tests/dbg/oob.ml:7:5: index 5 is not below 5" "$T/oob.out" && grep -q "^\[0 1 2\] 4" "$T/oob.out"; then
    pass=$((pass + 1))
else
    bad dbg/oob "no report of the index: $(head -2 "$T/oob.out" | tr '\n' ' ')"
fi
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
