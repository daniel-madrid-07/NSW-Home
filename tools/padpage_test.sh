#!/bin/bash
# The Controllers page's right-hand list (issue #18, Neyyorn's English shot at 2472x1407):
# offscreen stills of the page in several languages, window sizes and both themes, each
# checked by tools/padpage_check.py (one text size for every row, the text inside its row
# and the column, at most two lines). Both the identical-mode page (the console's five
# rows; six, "Configure Controllers" last, with a generic pad: state pads-gen) and the usual one
# (two rows) are checked. The Spanish page is the console's:
# its stills are compared with REF's, which must be identical.
#   bash tools/padpage_test.sh
#   EXE=<program>   the build to test (default build/dev.exe)
#   REF=<program>   a build to compare the Spanish page with (default ../../dockside/build/dev.exe)
#   T=<folder>      where to work (default: nswhome_padpage_test in the temporary directory; emptied first)
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
REF=${REF:-../../dockside/build/dev.exe}
T=${T:-${TMPDIR:-/tmp}/nswhome_padpage_test}
rm -rf "$T"
mkdir -p "$T/appdata" "$T/empty" "$T/shots"
W() { cygpath -w "$1"; }
unset NSWHOME_LIVE DOCKSIDE_LIVE NSWHOME_LANGMISS NSWHOME_SHOTSIZE
python tools/allgrid_check.py setup "$(W "$T")" 4 >/dev/null || exit 1
fails=0 n=0
shot() { # <program> <size> <state> <png>
  NSWHOME_SHOTSIZE=$2 NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/appdata")" \
    USERPROFILE="$(W "$T/empty")" LOCALAPPDATA="$(W "$T/empty")" ProgramFiles="$(W "$T/empty")" "$1" --shot "$3" "$(W "$4")" >/dev/null 2>&1
}
for lang in USen EUen EUde EUfr JPja EUru USpt EUit KRko CNzh EUnl EUes; do
  for size in 2472x1407 1920x1080 1280x720 2560x1080; do
    for theme in 2 2l; do
      for mode in on- "" on-gen; do
        rows=$([ "$mode" = on- ] && echo 5 || { [ "$mode" = on-gen ] && echo 6 || echo 2; })
        st=$([ "$mode" = on-gen ] && echo "on-pads-gen-sel-$theme" || echo "${mode}pads-$theme")
        png="$T/shots/${lang}_${size}_$st.png"
        shot "$EXE" $size "lang:$lang:$st" "$png"
        n=$((n+1))
        out=$(python tools/padpage_check.py "$(W "$png")" $rows) || { echo "  FAIL $lang $size $st"; echo "$out"; fails=$((fails+1)); }
      done
    done
  done
done
echo "$((n-fails)) of $n stills pass"
if [ -f "$REF" ]; then
  same=0 m=0
  for size in 1920x1080 2472x1407; do
    for st in on-pads-2 on-pads-2l pads-2 s1-on-pads; do
      a="$T/shots/es_${size}_${st}.png" b="$T/shots/ref_${size}_${st}.png"
      shot "$EXE" $size "lang:EUes:$st" "$a"; shot "$REF" $size "lang:EUes:$st" "$b"
      m=$((m+1))
      if python tools/ultrawide_check.py same "$(W "$a")" "$(W "$b")" >/dev/null; then same=$((same+1)); else echo "  FAIL Spanish $size $st differs from $REF"; fails=$((fails+1)); fi
    done
  done
  echo "Spanish: $same of $m identical to the reference"
fi
# Controller batteries on HOME (status bar, left of the clock) and the low-battery
# notice under it, with made-up pads ("fakepads:<spec>::<state>"): a wired XInput pad
# shows nothing, a pad with a level shows its mark (the layout's first and second styles), one at 10 % the notice too.
region() { # <a.png> <b.png> <x0> <y0> <x1> <y1>: prints "same" or "differs" (1920x1080 pixels)
  python -c "import sys; from PIL import Image, ImageChops; a, b = (Image.open(f).convert('RGB').crop(tuple(map(int, sys.argv[3:7]))) for f in sys.argv[1:3]); print('differs' if ImageChops.difference(a, b).getbbox() else 'same')" "$(W "$1")" "$(W "$2")" $3 $4 $5 $6
}
for theme in 2 2l 1; do
  for spec in "" xbox xbox:65 ds5:85 ds5:10 jc:100+pro:40; do
    shot "$EXE" 1920x1080 "fakepads:$spec::home-$theme" "$T/shots/batt_${theme}_${spec//[:+]/_}.png"
  done
  b="$T/shots/batt_${theme}_"
  x1=$([ $theme = 1 ] && echo 1530 || echo 1460) # (up to the clock, which moves on)
  want() { # <what> <expected> <got>
    n=$((n+1)); [ "$2" = "$3" ] || { echo "  FAIL batteries $theme: $1 ($3)"; fails=$((fails+1)); }
  }
  want "a wired XInput pad shows no mark" same "$(region "${b}.png" "${b}xbox.png" 1100 70 $x1 160)"
  want "an XInput pad with a level shows its mark" differs "$(region "${b}.png" "${b}xbox_65.png" 1100 70 $x1 160)"
  want "a pair and a Pro Controller show theirs" differs "$(region "${b}ds5_85.png" "${b}jc_100_pro_40.png" 1100 70 $x1 160)"
  want "no notice at 85 %" same "$(region "${b}.png" "${b}ds5_85.png" 1300 150 1880 240)"
  want "the notice at 10 %" differs "$(region "${b}ds5_85.png" "${b}ds5_10.png" 1300 150 1880 240)"
done
[ $fails -eq 0 ] && echo "padpage_test: all passed" || { echo "padpage_test: $fails failed"; exit 1; }
