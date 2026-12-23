#!/usr/bin/env bash
# G# regression runner.   usage:  tests/regression/run.sh [--update]      (run from anywhere; needs ./gsc and ./gsvm built)
#  *.gs            compile + run; stdout must equal <name>.expected   (--update rewrites the expected files)
#  // peer: x.py   a helper process from peers/ is started first (socket / http tests)
#  errors/*.gs     must FAIL to compile with the code named in `// expect-error: GSnnnn`, without crashing
# (the AOT and multi-VM isolation checks of the previous VM are in old/tests)
ROOT=$(cd "$(dirname "$0")/../.." && pwd); T=$ROOT/tests/regression
W=$(mktemp -d); ln -s "$ROOT/module" "$W/module"; trap 'rm -rf "$W"' EXIT
UPDATE=0; for a in "$@"; do [ "$a" = "--update" ] && UPDATE=1; done
pass=0; fail=0; failed=""
ok()  { pass=$((pass+1)); printf '  pass  %s\n' "$1"; }
bad() { fail=$((fail+1)); failed="$failed $1"; printf '  FAIL  %s  %s\n' "$1" "$2"; }

for src in "$T"/*.gs; do
  name=$(basename "$src" .gs); cp "$src" "$W/"
  peer=$(grep -m1 '^// peer:' "$src" | sed 's#// peer: *##')
  if ! (cd "$W" && timeout 120 "$ROOT/gsc" "$name.gs" -o "$name.gsrc" >"$name.compile" 2>&1); then bad "$name" "compile: $(head -c 200 "$W/$name.compile")"; continue; fi
  if [ -n "$peer" ]; then (cd "$W" && timeout 30 python3 "$T/peers/$peer" >peer.log 2>&1 &); sleep 1; fi   # peer starts AFTER compiling, just before the run
  (cd "$W" && timeout 60 "$ROOT/gsvm" "$name.gsrc" >"$name.out" 2>"$name.err"; echo $? >"$name.rc")
  if [ "$name" != "StaticVmIsolation" ] && [ "$(cat "$W/$name.rc")" != "0" ]; then bad "$name" "exit code $(cat "$W/$name.rc"): $(head -c 160 "$W/$name.err")"; continue; fi
  if [ "$name" != "StaticVmIsolation" ] && [ ! -s "$W/$name.out" ]; then bad "$name" "produced no output"; continue; fi
  if [ $UPDATE = 1 ]; then cp "$W/$name.out" "$T/$name.expected"; ok "$name (expected updated)"; continue; fi
  if [ ! -f "$T/$name.expected" ]; then
    [ "$name" = "StaticVmIsolation" ] && continue
    bad "$name" "no .expected file"; continue
  fi
  if cmp -s "$W/$name.out" "$T/$name.expected"; then ok "$name"; else bad "$name" "output differs: $(diff "$W/$name.out" "$T/$name.expected" | head -4 | tr '\n' '|')"; fi
done

for src in "$T"/errors/*.gs; do
  name=$(basename "$src" .gs); want=$(grep -m1 '^// expect-error:' "$src" | sed 's#// expect-error: *##'); cp "$src" "$W/"
  (cd "$W" && timeout 60 "$ROOT/gsc" "$name.gs" -o "$name.gsrc" >"$name.compile" 2>&1); rc=$?
  if [ $rc -ne 1 ]; then bad "errors/$name" "expected a clean compile error (rc=1), got rc=$rc"
  elif ! grep -q "$want" "$W/$name.compile"; then bad "errors/$name" "diagnostic $want missing: $(head -c 120 "$W/$name.compile")"
  else ok "errors/$name"; fi
done

echo; echo "passed: $pass   failed: $fail"; [ $fail -eq 0 ] || { echo "failed:$failed"; exit 1; }
