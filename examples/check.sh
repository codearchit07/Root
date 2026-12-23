#!/bin/bash
# Compiles every example with the typed compiler and reports how far each one gets.
#   RUNS      compiles and is accepted by the typed backend (run it with: ./gsvm out.gsrc)
#   FRONTEND  parses and type-checks; the typed backend does not support some feature of it yet
#   FAIL      a real front-end error
cd "$(dirname "$0")/.."
runs=0; front=0; fail=0
for f in examples/*.gs examples/native/main.gs examples/AutoImport/Shapes/Main.gs; do
    root=examples; case "$f" in examples/AutoImport/*) root=examples/AutoImport;; esac
    out=$(./gsc "$f" --module-dir module --project-root "$root" -o /tmp/gs_example.gsrc 2>&1)
    if echo "$out" | grep -q "^error\|^Error: [^T]"; then echo "FAIL      $f"; echo "$out" | grep -m1 -A3 "^error"; fail=$((fail+1))
    elif echo "$out" | grep -q "TirGen: unsupported"; then
        echo "FRONTEND  $f   ($(echo "$out" | grep -m1 -o 'unsupported in the typed backend: .*' | cut -c42-110))"; front=$((front+1))
    else echo "RUNS      $f"; runs=$((runs+1)); fi
done
echo "runs: $runs   front-end only: $front   fail: $fail"
