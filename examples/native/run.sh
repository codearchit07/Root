#!/bin/sh
# Builds the plugin and the G# program, then runs it and compares with expected.txt. Run from anywhere.
cd "$(dirname "$0")/../.." || exit 1
g++ -std=c++17 -O3 -fPIC -shared -Isrc/runtime examples/native/plugin.cpp -o examples/native/libdemo.so || exit 1
./gsc examples/native/main.gs -o /tmp/gs_native.gsrc >/dev/null || exit 1
./gsvm /tmp/gs_native.gsrc | diff - examples/native/expected.txt && echo "native example OK"
