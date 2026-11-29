#!/bin/sh
# Issue #13: builds tools/crackle_test.cpp and checks that the current queue
# (src/mixqueue.h) passes and the 0.3.2 queue (--old) fails. Silent: nothing
# is played, the runs are simulated and written as WAVs to $OUT (optional).
#   sh tools/crackle_test.sh [out-dir]
set -e
cd "$(dirname "$0")/.."
B=build/crackle_test
mkdir -p build
# The MixInto in crackle_test.cpp must still be main.cpp's, byte for byte
# (line endings aside).
mixbody() { tr -d '\r' < "$1" | awk '/^void MixInto\(/{on=1} on{print} on&&/^}/{exit}'; }
mixbody src/main.cpp > build/mix_main.txt
mixbody tools/crackle_test.cpp > build/mix_test.txt
if [ ! -s build/mix_main.txt ] || ! cmp -s build/mix_main.txt build/mix_test.txt; then
  echo "crackle_test.cpp: MixInto differs from src/main.cpp, copy it again"; diff build/mix_main.txt build/mix_test.txt; exit 1
fi
if command -v cl >/dev/null 2>&1; then
  cl //nologo //std:c++17 //O2 //EHsc //W4 tools/crackle_test.cpp //Fe$B.exe //Fobuild/ >/dev/null
  EXE=$B.exe
else
  ${CXX:-g++} -std=c++17 -O2 -Wall -Wextra -o $B tools/crackle_test.cpp
  EXE=$B
fi
echo "== new"; ./$EXE $1
echo "== old (must fail)"
# These runs are meant to fail: their closing "FAILED" is shown as expected.
expect() { sed 's/^FAILED$/failed, as expected/' build/crackle_run.txt; }
if ./$EXE --old $1 > build/crackle_run.txt; then expect; echo "the old queue passed: the test does not catch the bug"; exit 1; fi
expect
echo "== 0.3.3 stream open (must fail)"
if ./$EXE --cold $1 > build/crackle_run.txt; then expect; echo "the 0.3.3 stream open passed: the test does not catch the first-sound crackle"; exit 1; fi
expect
echo "crackle_test: ok"
