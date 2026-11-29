#!/bin/sh
# Issue #13: builds tools/crackle_test.cpp and checks that the current queue
# (src/mixqueue.h) passes and the 0.3.2 queue (--old) fails. Silent: nothing
# is played, the runs are simulated and written as WAVs to $OUT (optional).
#   sh tools/crackle_test.sh [out-dir]
set -e
cd "$(dirname "$0")/.."
B=build/crackle_test
mkdir -p build
if command -v cl >/dev/null 2>&1; then
  cl //nologo //std:c++17 //O2 //EHsc //W4 tools/crackle_test.cpp //Fe$B.exe //Fobuild/ >/dev/null
  EXE=$B.exe
else
  ${CXX:-g++} -std=c++17 -O2 -Wall -Wextra -o $B tools/crackle_test.cpp
  EXE=$B
fi
echo "== new"; ./$EXE $1
echo "== old (must fail)"
if ./$EXE --old $1; then echo "the old queue passed: the test does not catch the bug"; exit 1; fi
echo "crackle_test: ok"
