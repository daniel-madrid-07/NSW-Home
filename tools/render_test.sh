#!/bin/bash
# The window's drawing and its fallbacks (issue #15), on a window that is never shown:
# every way of drawing is made to fail in turn (NSWHOME_GFX_FAULT) and the log says which
# one drew; a lost device, presents that never come back from the refresh, NSWHOME_RENDERER,
# the message shown when nothing can draw, and --version.
#   bash tools/render_test.sh
#   EXE=<program>   the build to test (default build/dev.exe)
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
T=${T:-${TMPDIR:-/tmp}/nswhome_render_test}
rm -rf "$T"
mkdir -p "$T/data" "$T/emu"
W() { cygpath -w "$1"; }
unset NSWHOME_LOG NSWHOME_RENDERER NSWHOME_GFX_FAULT
fails=0
n=0
# <name> <fault> <renderer> <what the log must say>...
check() {
  local name=$1 fault=$2 force=$3; shift 3
  n=$((n+1))
  local log="$T/$n.log"
  NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/emu")" NSWHOME_GFX_FAULT="$fault" NSWHOME_RENDERER="$force" \
    "$EXE" --rendertest "$(W "$log")" >/dev/null 2>&1
  local rc=$? bad=""
  [ $rc = 0 ] || bad="exit $rc"
  for want in "$@"; do grep -qF -- "$want" "$log" 2>/dev/null || bad="$bad; no \"$want\""; done
  if [ -n "$bad" ]; then echo "FAIL $name:$bad"; fails=$((fails+1)); sed 's/^/    /' "$log" 2>/dev/null | tail -25
  else echo "ok   $name: $(grep -o 'renderer=[^=]*failed' "$log" | sed 's/ failed//')"; fi
}
ok="failed=0 presented=1 drawn=40"
check "first choice" "" "" "adapter 0:" "window's monitor:" "rendertest: renderer=hardware" "$ok" "first frame drawn in the window"
check "monitor's GPU fails" "hwmon" "" "rendertest: renderer=hardware (default GPU)" "$ok"
check "both GPUs fail" "hwmon,hwdef" "" "rendertest: renderer=WARP" "$ok"
check "WARP fails too" "hwmon,hwdef,warp" "" "rendertest: renderer=software window target" "$ok"
check "nothing works" "hwmon,hwdef,warp,software" "" "NO WAY TO DRAW" "renderer=none failed=1 presented=0" "message pixels dark="
check "presents fail" "present" "" "rendertest: renderer=software window target" "$ok"
check "device lost" "lost" "" "device lost" "rendertest: renderer=hardware" "failed=0 presented=1"
check "refresh never comes" "vblank" "" "clock is now a timer" "rendertest: renderer=hardware" "$ok"
check "forced hw" "" "hw" "rendertest: renderer=hardware" "$ok"
check "forced warp" "" "warp" "rendertest: renderer=WARP" "$ok"
check "forced software" "" "software" "rendertest: renderer=software window target" "$ok"
check "forced warp fails" "warp" "warp" "renderer=none failed=1"
# The message must be light letters on black, not a white window.
grep -h "message pixels" "$T"/*.log | while read -r line; do
  d=$(echo "$line" | sed 's/.*dark=\([0-9]*\).*/\1/'); l=$(echo "$line" | sed 's/.*light=\([0-9]*\).*/\1/')
  [ "$d" -gt 150000 ] && [ "$l" -gt 200 ] || echo "FAIL message pixels: $line"
done | tee "$T/msg"
[ -s "$T/msg" ] && fails=$((fails+1))
# Without NSWHOME_LOG the log is written to the data folder only when the setup fails.
dl() { rm -rf "$T/d2"; mkdir -p "$T/d2"; NSWHOME_DATA="$(W "$T/d2")" NSWHOME_EMUDATA="$(W "$T/emu")" NSWHOME_GFX_FAULT="$1" "$EXE" --rendertest - >/dev/null 2>&1; }
dl ""; if [ -e "$T/d2/nswhome.log" ]; then echo "FAIL a setup that worked wrote nswhome.log"; fails=$((fails+1)); else echo "ok   no log when all is well"; fi
dl "hwmon"; if grep -q "fault injected" "$T/d2/nswhome.log" 2>/dev/null && grep -q "adapter 0:" "$T/d2/nswhome.log"; then echo "ok   a failed step writes nswhome.log by itself"; else echo "FAIL no nswhome.log after a failed step"; fails=$((fails+1)); fi
v=$("$EXE" --version 2>&1)
case "$v" in "NSW-Home "[0-9]*) echo "ok   --version: $v";; *) echo "FAIL --version printed \"$v\""; fails=$((fails+1));; esac
echo "$fails failed"
[ $fails = 0 ]
