#!/bin/sh
# The tests: each tests/NAME.ml is compiled and run (its stdin tests/NAME.in, if there is one), its output (and "exit=N" when not 0) compared with tests/NAME.out;
# its s-expressions (ml --sx) must read back to themselves and compile to a program with the same output. Each
# tests/err/NAME.ml must fail with the message its first line names (# expect: TEXT).
ML=${1:-build/ml}
case $ML in /*) ;; *) ML=$(pwd)/$ML ;; esac
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
pass=0
fail=0
bad() { echo "FAIL $1: $2"; fail=$((fail + 1)); }
for f in tests/*.ml; do
    n=$(basename "$f" .ml)
    out=$T/$n.out
    "$ML" "$f" -o "$T/$n" 2> "$T/$n.err" || { bad "$n" "does not compile: $(head -1 "$T/$n.err")"; continue; }
    in=/dev/null
    [ -f "tests/$n.in" ] && in="tests/$n.in"
    "$T/$n" < "$in" > "$out" 2>&1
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
    "$ML" "tests/.$n.sx.ml" -o "$T/$n.x" && "$T/$n.x" < "$in" > "$T/$n.xout" 2>&1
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
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
