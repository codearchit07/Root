#!/bin/bash
# Typed-backend tests: every tests/typed/X.gs is compiled by ./gsc, run by ./gsvm and must print exactly X.expected.
# (Fib, Numeric and Strings were first verified line-by-line against the previous VM; NarrowTypes holds the fixed-width / implicit-conversion
#  semantics the typed backend implements exactly and the previous VM did not.)   usage: tests/typed/run.sh [--update]
ROOT=$(cd "$(dirname "$0")/../.." && pwd); T=$ROOT/tests/typed
W=$(mktemp -d); ln -s "$ROOT/module" "$W/module"; ln -s "$T/vtest" "$W/vtest"; trap 'rm -rf "$W"' EXIT
pass=0; fail=0
for src in "$T"/*.gs; do
  b=$(basename "$src" .gs); cp "$src" "$W/"
  if ! (cd "$W" && "$ROOT/gsc" "$b.gs" -o "$b.gsrc" >"$b.compile" 2>&1); then echo "FAIL $b: compile: $(head -c 200 "$W/$b.compile")"; fail=$((fail+1)); continue; fi
  (cd "$W" && timeout 60 "$ROOT/gsvm" "$b.gsrc" >"$b.out" 2>&1)
  if [ "$1" = "--update" ]; then cp "$W/$b.out" "$T/$b.expected"; pass=$((pass+1)); continue; fi
  if cmp -s "$W/$b.out" "$T/$b.expected"; then pass=$((pass+1)); else echo "FAIL $b"; diff "$W/$b.out" "$T/$b.expected" | head -6; fail=$((fail+1)); fi
done
echo "typed backend: passed $pass failed $fail"
[ $fail = 0 ]
