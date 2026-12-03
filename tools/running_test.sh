#!/bin/bash
# The running game (issue #17), offscreen: a game that starts goes first in the home row and in the
# all-software grid at once, with the cursor on it when HOME brings the menu back, in both menu
# styles; and starting another game while one is open takes one confirmation: the open one closes
# and the chosen one starts by itself (emulator -> emulator, emulator -> PC program, PC program ->
# emulator, the same emulator with another game), or, when the open one does not close, the start
# is given up with a message. Pictures of the states are kept in $T/shots.
#   bash tools/running_test.sh
#   EXE=<program>   the build to test (default build/dev.exe)
#   T=<folder>      where to work (default: nswhome_running_test in the temporary directory; emptied first)
# An offscreen run starts nothing: it logs the command line it would run ("would launch"), and the
# STATE step logs the menu's state (ui::DebugState).
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
T=${T:-${TMPDIR:-/tmp}/nswhome_running_test}
rm -rf "$T"
mkdir -p "$T/data" "$T/appdata" "$T/games" "$T/keys" "$T/shots" "$T/seq" "$T/empty" "$T/emu/Eden" "$T/emu/Ryujinx" "$T/prog"
W() { cygpath -w "$1"; }
export NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/appdata")"
unset NSWHOME_LIVE DOCKSIDE_LIVE NSWHOME_LANGMISS
CFG="$T/data/config.json"
nsw() { USERPROFILE="$(W "$T/empty")" LOCALAPPDATA="$(W "$T/empty")" ProgramFiles="$(W "$T/empty")" "$@"; }
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails+1)); }
expect() { if [ "$2" = "$3" ]; then ok "$1: $3"; else bad "$1: wanted [$3], got [$2]"; fi; }

GA=0100aaaa00000000; GB=0100bbbb00000000; GC=0100cccc00000000
python tools/make_fake_nsp.py "$T/games/A.nsp" "$T/keys" $GA "0=Game A|Pub" "6=Juego A|Pub" >/dev/null
python tools/make_fake_nsp.py "$T/games/B.nsp" "$T/keys" $GB "0=Game B|Pub" "6=Juego B|Pub" >/dev/null
python tools/make_fake_nsp.py "$T/games/C.nsp" "$T/keys" $GC "0=Game C|Pub" "6=Juego C|Pub" >/dev/null
# (the emulators and the program are never started: any file will do)
for f in "$T/emu/Eden/eden.exe" "$T/emu/Ryujinx/Ryujinx.exe" "$T/prog/game.exe"; do echo x > "$f"; done

# seed <style>: one user; played, newest first: A, B, the PC program, C. Game C has Ryujinx as its
# own emulator, the others the default Eden.
seed() {
python - "$(W "$T")" "$1" "$(W "$T/emu/Eden/eden.exe")" "$(W "$T/emu/Ryujinx/Ryujinx.exe")" "$(W "$T/prog/game.exe")" $GA $GB $GC <<'PY'
import json, os, sys
t, style, eden, ryu, prog, ga, gb, gc = sys.argv[1:9]
u = "0123456789abcdef0123456789abcdef"
c = {"setupDone": True, "friendsAsked": True, "emuIdent": 1, "menuStyle": int(style), "identical": True, "sounds": False,
     "defaultEmu": "eden", "currentUser": 0, "users": [{"id": u, "name": "Ana"}],
     "ownKeys": os.path.join(t, "keys"), "gameDirs": [os.path.join(t, "games")],
     "emulators": {"eden": eden, "ryujinx": ryu}, "perGame": {gc: "ryujinx"},
     "pcGames": [{"id": "pc:1", "exe": prog, "name": "Programa", "args": ""}],
     "played": {u + "/" + ga: {"last": "2026-01-04T10:00:00Z", "seconds": 60},
                u + "/" + gb: {"last": "2026-01-03T10:00:00Z", "seconds": 60},
                u + "/pc:1": {"last": "2026-01-02T10:00:00Z", "seconds": 60},
                u + "/" + gc: {"last": "2026-01-01T10:00:00Z", "seconds": 60}}}
json.dump(c, open(os.path.join(t, "data", "config.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
PY
}
# run <name> <frames> <script>: the run's log in $T/<name>.log, its last frame in shots/<name>.png
run() {
    rm -f "$T/data/debug.log"; rm -rf "$T/seq"; mkdir -p "$T/seq"
    nsw "$EXE" --no-setup --log --shotseq home "$(W "$T/seq")" "$2" "$3" >/dev/null 2>&1 || bad "$1: exit $?"
    tr -d '\r' < "$T/data/debug.log" > "$T/$1.log" 2>/dev/null
    cp "$(ls "$T/seq"/*.png | sort -V | tail -1)" "$T/shots/$1.png" 2>/dev/null
}
state() { grep -a "state:" "$T/$1.log" | sed -n "$2p" | sed 's/^.*state: //'; }
field() { echo "$1" | tr ' ' '\n' | grep "^$2=" | cut -d= -f2; }
launched_ids() { grep -a "would launch" "$T/$1.log" | grep -o "[A-Z]\.nsp\|game\.exe" | tr '\n' ' ' | sed 's/ $//'; }
# The playing order saved in config.json, newest first.
saved() { python -c "
import json,sys; c=json.load(open(sys.argv[1],encoding='utf-8')); p=c['played']
print(','.join(k.split('/')[1] for k in sorted(p, key=lambda k: p[k]['last'], reverse=True)))" "$(W "$CFG")"; }

for style in 1 2; do
echo "style $style"
seed $style
echo " 1. the started game goes first at once, the cursor on it back on HOME"
# The third tile (the PC program) is started; the menu comes back with HOME while it runs.
run s${style}_home 420 "STATE@5,RIGHT@10,RIGHT@20,A@40,STATE@300,HOME@320,STATE@410"
s0=$(state s${style}_home 1); s1=$(state s${style}_home 2); s2=$(state s${style}_home 3)
expect "order before" "$(field "$s0" order)" "$GA,$GB,pc:1,$GC"
expect "started" "$(launched_ids s${style}_home)" "game.exe"
expect "running while in the game" "$(field "$s1" running)" "pc:1"
expect "order while it runs" "$(field "$s1" order)" "pc:1,$GA,$GB,$GC"
expect "back on HOME: screen/depth" "$(field "$s2" screen)/$(field "$s2" depth)" "$(field "$s0" screen)/1"
expect "back on HOME: cursor on the running game" "$(field "$s2" row)/$(field "$s2" gi)" "1/0"
expect "back on HOME: order" "$(field "$s2" order)" "pc:1,$GA,$GB,$GC"
expect "saved order" "$(saved)" "pc:1,$GA,$GB,$GC"

echo " 2. the all-software grid has the same order"
seed $style
run s${style}_all 520 "RIGHT@10,A@30,HOME@300,STATE@380,DOWN@390,STATE@460"
s=$(state s${style}_all 1)
expect "order" "$(field "$s" order)" "$GB,$GA,pc:1,$GC"

# 3. switching: <name> <tile of the first game> <tile of the second> <the two started>
switch() {
    seed $style
    local moves1="" moves2="" f=10
    for ((k=0; k<$2; k++)); do moves1+="RIGHT@$f,"; f=$((f+12)); done
    # Started, HOME, then the second game's tile: the started one is first now, so the second is
    # found by its id in the new order.
    run sw_$1_pre 340 "${moves1}A@60,HOME@200,STATE@330"
    local order=$(field "$(state sw_$1_pre 1)" order)
    local want=$3 idx=0 i=0
    for id in ${order//,/ }; do [ "$id" = "$want" ] && idx=$i; i=$((i+1)); done
    f=360
    for ((k=0; k<idx; k++)); do moves2+="RIGHT@$f,"; f=$((f+12)); done
    seed $style # (the run above saved its start)
    # A on it: the question; A on "Cerrar programa" (the dialog starts on its last button); no
    # further press: the second game must start by itself.
    run sw_$1 900 "${moves1}A@60,HOME@200,${moves2}A@420,STATE@470,RIGHT@480,A@500,STATE@560,STATE@880"
    local q=$(state sw_$1 1) e=$(state sw_$1 3)
    expect "$1: a question" "$(field "$q" dialog)" "1"
    expect "$1: started, one confirmation" "$(launched_ids sw_$1)" "$4"
    expect "$1: the second runs" "$(field "$e" running)" "$3"
    expect "$1: and is first" "$(field "$e" order | cut -d, -f1)" "$3"
    expect "$1: no message left" "$(field "$e" dialog)" "0"
}
echo " 3. another game while one is open: confirm, the open one closes, the chosen one starts"
switch emu-emu 1 $GC "B.nsp C.nsp"     # Eden -> Ryujinx
switch emu-pc 0 pc:1 "A.nsp game.exe"   # emulator -> PC program
switch pc-emu 2 $GB "game.exe B.nsp"   # PC program -> emulator
switch same 0 $GB "A.nsp B.nsp"        # the same emulator, another game

echo " 4. the open one does not close: given up after the wait, with a message"
seed $style
run s${style}_stuck 1500 "RIGHT@10,A@40,HOME@200,NOCLOSE@300,RIGHT@340,A@360,RIGHT@400,A@420,STATE@500,STATE@1460"
w=$(state s${style}_stuck 1); e=$(state s${style}_stuck 2)
expect "waiting: still the first running" "$(field "$w" running)" "$GB"
expect "nothing else started" "$(launched_ids s${style}_stuck)" "B.nsp"
expect "message" "$(field "$e" dialog)" "1"

echo " 5. while it closes: a dialog holds the menu; its button gives the start up, no message later"
seed $style
run s${style}_cancel 1500 "RIGHT@10,A@40,HOME@200,NOCLOSE@300,RIGHT@340,A@360,RIGHT@400,A@420,STATE@470,A@500,STATE@560,A@600,STATE@700,STATE@1460"
a=$(state s${style}_cancel 1); b=$(state s${style}_cancel 2); c=$(state s${style}_cancel 3); d=$(state s${style}_cancel 4)
expect "waiting dialog" "$(field "$a" dialog)" "1"
expect "button closes it" "$(field "$b" dialog)" "0"
expect "A on the closing game: the wait again, no resume" "$(field "$c" dialog)/$(field "$c" screen)" "1/$(field "$b" screen)"
expect "nothing else started" "$(launched_ids s${style}_cancel)" "B.nsp"
expect "no message after the wait" "$(field "$d" dialog)" "0"

echo " 6. HOME while it closes gives the start up; another tile then shows the wait, starts nothing"
seed $style
run s${style}_home2 1500 "RIGHT@10,A@40,HOME@200,NOCLOSE@300,RIGHT@340,A@360,RIGHT@400,A@420,HOME@480,RIGHT@520,RIGHT@540,A@560,STATE@620,A@660,STATE@1460"
a=$(state s${style}_home2 1); d=$(state s${style}_home2 2)
expect "another tile: the wait dialog" "$(field "$a" dialog)" "1"
expect "nothing else started" "$(launched_ids s${style}_home2)" "B.nsp"
expect "no message after the wait" "$(field "$d" dialog)" "0"

echo " 7. HOME in the game (issue #31): held, the quick settings over the game (second style); short, HOME"
seed $style
# (GHOME: the pad's HOME while the game has the screen, as the window's pad loop reads it.)
run s${style}_qhold 520 "RIGHT@10,A@40,STATE@290,GHOME:1@300,GHOME:1@340,STATE@345,GHOME:1@370,STATE@380,GHOME:0@390,B@400,STATE@500"
g=$(state s${style}_qhold 1); w=$(state s${style}_qhold 2); h=$(state s${style}_qhold 3); e=$(state s${style}_qhold 4)
if [ $style = 2 ]; then
    expect "held, before the hold time: nothing yet" "$(field "$w" screen)/$(awk '/state:/{n++} n<2 && /quick settings over the game$/{c++} END{print c+0}' "$T/s${style}_qhold.log")" "$(field "$g" screen)/0"
    expect "held: the panel, HOME not shown" "$(field "$h" screen)/$(grep -ac "quick settings over the game$" "$T/s${style}_qhold.log")" "$(field "$g" screen)/1"
    expect "B: back to the game" "$(field "$e" screen)/$(grep -ac "resume (quick settings closed)" "$T/s${style}_qhold.log")" "$(field "$g" screen)/1"
else
    expect "held: HOME at once (no panel in this style)" "$(field "$w" screen)/$(field "$w" depth)" "$(field "$s0" screen)/1"
fi
run s${style}_qshort 420 "RIGHT@10,A@40,GHOME:1@300,GHOME:0@310,STATE@400"
q=$(state s${style}_qshort 1)
expect "short press: HOME" "$(field "$q" screen)/$(field "$q" depth)/$(grep -ac "quick settings over the game$" "$T/s${style}_qshort.log")" "$(field "$s0" screen)/1/0"
if [ $style = 2 ]; then
echo " 8. the quick settings over the live game (issue #31): the game goes on, the panel in a window of its own, the volume slider"
seed $style
# (NSWHOME_QUICK_LIVE=1: the hold takes the live way as over the game viewer; the panel's window
# picture is written to quick_layer.png. The system volume is never touched: a stand-in at 50.)
rm -f "$T/data/quick_layer.png"
NSWHOME_QUICK_LIVE=1 run s${style}_qlive 470 "RIGHT@10,A@40,STATE@290,GHOME:1@300,GHOME:1@370,STATE@380,DOWN@390,RIGHT@400,RIGHT@410,STATE@420,LEFT@430,STATE@440"
g=$(state s${style}_qlive 1); h=$(state s${style}_qlive 2); u=$(state s${style}_qlive 3); d=$(state s${style}_qlive 4)
expect "held: the panel over the live game, on its first row, HOME not shown" "$(field "$h" screen)/$(field "$h" quick | cut -d, -f1-4)/$(grep -ac "quick settings: the game goes on behind them" "$T/s${style}_qlive.log")" "$(field "$g" screen)/1,1,0,50/1"
expect "down, right twice: the volume row, 60" "$(field "$u" quick | cut -d, -f3-4)" "1,60"
expect "left: 55" "$(field "$d" quick | cut -d, -f3-4)" "1,55"
expect "the panel's own picture: as tall as the screen, the panel's width, dark and opaque with light writing" "$(python - "$(W "$T/data/quick_layer.png")" <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGBA"); w, h = im.size
px = list(im.getdata())
opaque = sum(1 for p in px if p[3] >= 200) / len(px)
light = sum(1 for p in px if p[3] >= 200 and min(p[:3]) > 200)
print("%d,%s,%s,%s" % (h, 700 <= w <= 760, opaque > 0.9, light > 500))
PY
)" "1080,True,True,True"
NSWHOME_QUICK_LIVE=1 run s${style}_qliveb 520 "RIGHT@10,A@40,STATE@290,GHOME:1@300,GHOME:1@370,B@400,STATE@500"
g=$(state s${style}_qliveb 1); e=$(state s${style}_qliveb 2)
expect "B: back to the game, the panel gone" "$(field "$e" screen)/$(field "$e" quick | cut -d, -f1-2)/$(grep -ac "resume (quick settings closed)" "$T/s${style}_qliveb.log")" "$(field "$g" screen)/0,0/1"
fi
done
echo "pictures in $T/shots"
echo "$fails failure(s)"
exit $((fails > 0))
