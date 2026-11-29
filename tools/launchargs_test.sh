#!/bin/bash
# Launch options (issue #12), end to end and offscreen: the words typed for a PC program, for an
# emulator install and for one game reach the started program's argv exactly, in the right place,
# without the switches NSW-Home already puts there; the entries that take them save what is typed;
# and a long name of a game with no picture stays inside its tile (pictures to look at), while one
# that fits is drawn as 0.3.1 did (REF=<0.3.1 build>, default C:/ALL/Coding/dockside/build/dev.exe).
#   bash tools/launchargs_test.sh
#   EXE=<program>   the build to test (default build/dev.exe)
#   T=<folder>      where to work (default: nswhome_launchargs_test in the temporary directory; emptied first)
# The "programs" and "emulators" are copies of build/argecho.exe (tools/build_argecho.bat), which
# writes the argv it gets to a file. An offscreen run starts nothing: it logs the command line it
# would run, and argecho --spawn starts exactly that line as NSW-Home does (CreateProcessW with the
# program and the whole line), so what the stand-in writes is what the program would get.
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
ECHO=./build/argecho.exe
[ -f "$ECHO" ] || { echo "build/argecho.exe missing: run tools\\build_argecho.bat"; exit 2; }
T=${T:-${TMPDIR:-/tmp}/nswhome_launchargs_test}
rm -rf "$T"
mkdir -p "$T/data" "$T/appdata" "$T/games" "$T/keys" "$T/shots" "$T/seq" "$T/empty"
W() { cygpath -w "$1"; }
export NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/appdata")"
unset NSWHOME_LIVE DOCKSIDE_LIVE NSWHOME_LANGMISS
CFG="$T/data/config.json"
nsw() { USERPROFILE="$(W "$T/empty")" LOCALAPPDATA="$(W "$T/empty")" ProgramFiles="$(W "$T/empty")" "$@"; }
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails+1)); }
expect() { if [ "$2" = "$3" ]; then ok "$1: $3"; else bad "$1: wanted [$3], got [$2]"; fi; }

GA=0100abcd12340000
python tools/make_fake_nsp.py "$T/games/Mi juego (ES).nsp" "$T/keys" $GA "0=Game A|Pub" "6=Juego A|Pub" >/dev/null
GAME="$(W "$T/games/Mi juego (ES).nsp")"
mkdir -p "$T/emu/Eden" "$T/emu/Ryujinx" "$T/prog dir"
cp "$ECHO" "$T/emu/Eden/eden.exe"; cp "$ECHO" "$T/emu/Ryujinx/Ryujinx.exe"; cp "$ECHO" "$T/prog dir/game.exe"
EDEN="$(W "$T/emu/Eden/eden.exe")"; RYU="$(W "$T/emu/Ryujinx/Ryujinx.exe")"; PROG="$(W "$T/prog dir/game.exe")"

# seed <default emulator> <python dict of keys to change>: one user, the game folder, both
# emulators, no PC program.
seed() {
python - "$(W "$T")" "$1" "$2" "$EDEN" "$RYU" "$PROG" <<'PY'
import json, os, sys
t, emu, extra, eden, ryu, prog = sys.argv[1:7]
c = {"setupDone": True, "friendsAsked": True, "emuIdent": 1, "menuStyle": 1, "identical": True, "sounds": False,
     "defaultEmu": emu, "currentUser": 0, "users": [{"id": "0123456789abcdef0123456789abcdef", "name": "Ana"}],
     "ownKeys": os.path.join(t, "keys"), "gameDirs": [os.path.join(t, "games")],
     "emulators": {"eden": eden, "ryujinx": ryu}, "pcGames": []}
c.update(eval(extra, {"prog": prog}))
json.dump(c, open(os.path.join(t, "data", "config.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
PY
}
q() {
python - "$(W "$CFG")" "$1" <<'PY'
import io, json, sys
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', newline='\n')
c = json.load(open(sys.argv[1], encoding='utf-8'))
print(eval(sys.argv[2]))
PY
}
# argv: the command line a start of the home row's first tile would run, started with argecho;
# prints the argv the program got from argv[1] on, "[word]" each.
argv() {
    rm -f "$T/data/debug.log" "$T/out.txt" "$T/cmd.txt"
    nsw "$EXE" --no-setup --log --shotseq home-2 "" 400 "A@12,LEFT@50,LEFT@54,LEFT@58,A@90" >/dev/null 2>&1 || bad "launch: exit $?"
    grep -a "would launch" "$T/data/debug.log" | sed 's/^.*would launch: //' | tr -d '\r' | tail -1 > "$T/cmd.txt"
    ARGECHO_OUT="$(W "$T/out.txt")" "$ECHO" --spawn "$(W "$T/cmd.txt")" || bad "spawn: exit $? ($(cat "$T/cmd.txt"))"
    grep -a '^arg ' "$T/out.txt" | grep -av '^arg 0:' | sed 's/^arg [0-9]*: //' | tr -d '\r\n'
}
# typed <text>: a --shotseq script typing it on the computer's keyboard, then Enter.
typed() { python -c "import sys; s=sys.argv[1]; print(','.join('CHAR:%s@%d' % (ch, 4 + 2 * i) for i, ch in enumerate(s)) + ',ENTER@%d' % (8 + 2 * len(s)))" "$1"; }
pic() { # pic <name> <state> <frames> [script]: the last frame kept as shots/<name>.png
    rm -rf "$T/seq"; mkdir -p "$T/seq"
    nsw "$EXE" --no-setup --shotseq "$2" "$(W "$T/seq")" "$3" "${4:-NOP@0}" >/dev/null 2>&1 || bad "$2: exit $?"
    cp "$(ls "$T/seq"/*.png | tail -1)" "$T/shots/$1.png"
}

echo "1. a PC program: the words go after the program's quoted path, as typed"
PCONLY="{'emulators': {}, 'gameDirs': [], 'pcGames': [{'id': 'pc:1', 'exe': prog, 'name': 'Programa', 'args': ''}]}"
seed eden "$PCONLY"
expect "no words: nothing after the program" "$(argv)" ""
nsw "$EXE" --no-setup --shotseq entry-pcargs "" 300 "$(typed '-f -g "D:\Juegos\Mi juego.nsp" --level 3')" >/dev/null 2>&1 || bad "entry: exit $?"
expect "the entry saved what was typed" "$(q "c['pcGames'][0]['args']")" '-f -g "D:\Juegos\Mi juego.nsp" --level 3'
expect "argv" "$(argv)" '[-f][-g][D:\Juegos\Mi juego.nsp][--level][3]'
pic pc_entry entry-pcargs 40
pic pc_options options 40

echo "2. a yuzu-family install (Eden): its words go before -g <game>; NSW-Home's own are left out"
seed eden "{'emuArgs': {'eden': '-f -g other.nsp --mute \"x y\" 100%s'}}"
expect "argv" "$(argv)" "[-f][--mute][x y][100%s][-g][$GAME]"
echo "3. the same game with words of its own: used instead of the install's"
seed eden "{'emuArgs': {'eden': '--mute'}, 'gameArgs': {'$GA': '-c \"my cfg\"'}}"
expect "argv" "$(argv)" "[-f][-c][my cfg][-g][$GAME]"
echo "4. a Ryujinx-family install: after --profile and --fullscreen, before the game"
seed ryujinx "{'emuArgs': {'ryujinx': '--fullscreen -p Bob --graphics-backend Vulkan x.xci'}}"
expect "argv" "$(argv)" "[--profile][Ana][--fullscreen][--graphics-backend][Vulkan][$GAME]"
echo "5. none typed: NSW-Home's command lines as before"
seed eden "{}"
expect "argv (Eden)" "$(argv)" "[-f][-g][$GAME]"
if grep -q '"emuArgs"\|"gameArgs"' "$CFG"; then bad "keys written with nothing in them"; else ok "no emuArgs / gameArgs keys written when empty"; fi
seed ryujinx "{}"
expect "argv (Ryujinx)" "$(argv)" "[--profile][Ana][--fullscreen][$GAME]"

echo "6. the entries: an install's (Settings > NSW-Home > the emulator > Opciones de inicio) and a game's"
seed eden "{}"
nsw "$EXE" --no-setup --shotseq "emus-manage-eden:args" "" 200 "$(typed '-f --mute')" >/dev/null 2>&1 || bad "entry: exit $?"
expect "the install's words saved" "$(q "c.get('emuArgs')")" "{'eden': '-f --mute'}"
expect "and used, -f once" "$(argv)" "[-f][--mute][-g][$GAME]"
nsw "$EXE" --no-setup --shotseq entry-gameargs "" 200 "$(typed '  --solo  ')" >/dev/null 2>&1 || bad "entry: exit $?"
expect "the game's words saved, trimmed" "$(q "c.get('gameArgs')")" "{'$GA': '--solo'}"
expect "and used instead" "$(argv)" "[-f][--solo][-g][$GAME]"
nsw "$EXE" --no-setup --shot "dumpoptions:$(W "$T/opt.txt")" "$(W "$T/seq.png")" >/dev/null 2>&1
expect "the game's options show them" "$(grep -a 'Opciones de inicio' "$T/opt.txt" | cut -f4 | head -1 | tr -d '\r')" "--solo"
pic emu_manage emus-manage-eden 40
pic emu_entry "emus-manage-eden:args" 40
pic game_options emus-options 40
nsw "$EXE" --no-setup --shotseq entry-gameargs "" 200 "BKSP@2,BKSP@3,BKSP@4,BKSP@5,BKSP@6,BKSP@7,ENTER@12" >/dev/null 2>&1
expect "emptied: the install's again" "$(q "c.get('gameArgs')")" "None"

echo "7. a long name of a game with no picture stays inside its tile (pictures only)"
LONG="Demon Slayer - Kimetsu no Yaiba- The Hinokami Chronicles [Character Unlock Key Kimetsu Academy Set and more]"
python tools/make_fake_nsp.py "$T/games/b.nsp" "$T/keys" 0100abcd56780000 "0=$LONG|Pub|-" "6=$LONG|Pub|-" >/dev/null
for st in 1 2; do
  for th in dark light; do
    seed eden "{'menuStyle': $st, 'dark': $([ $th = dark ] && echo True || echo False)}"
    pic "longname_home_s${st}_$th" home 30
    pic "longname_all_s${st}_$th" all 30
  done
done
echo "8. words typed carelessly never swallow the game"
rm -f "$T/games/b.nsp" # (section 7's game: the first tile is the one of section 1 again)
seed eden "{'emuArgs': {'eden': '--title \"abc'}}"
expect "an unclosed quote ends with its word" "$(argv)" "[-f][--title][abc][-g][$GAME]"
seed eden "{'emuArgs': {'eden': '-r \"D:\\Ryu data\\\\\" --x'}}"
expect "a backslash before the closing quote stays itself" "$(argv)" "[-f][-r][D:\Ryu data\][--x][-g][$GAME]"
seed eden "{'emuArgs': {'eden': '\"\" --x'}}"
expect "an empty word is kept" "$(argv)" "[-f][][--x][-g][$GAME]"
seed ryujinx "{'emuArgs': {'ryujinx': '--fullscreen=yes --profile=Bob --mod x.nsp y.nsp'}}"
expect "--switch=value forms left out; a dump given to a switch kept" "$(argv)" "[--profile][Ana][--fullscreen][--mod][x.nsp][$GAME]"
seed eden "{'emuArgs': {'eden': '-g=z.nsp -f=1 --keep'}}"
expect "-g=… and -f=… left out (yuzu)" "$(argv)" "[-f][--keep][-g][$GAME]"

echo "9. names on tiles: one long word breaks over the lines; names that fit unchanged from 0.3.1"
rm -f "$T/games/"*.nsp
i=1; for nm in "Short" "The Legend of Something Quite Long Here" "Supercalifragilisticexpialidociousandevenlongerwordwithoutanyspaces" "Supercalifragilisticexpialidociousandevenlongerwordwithoutanyspacesthatgoesonandonforeverandeverandeverandeverandever"; do
  python tools/make_fake_nsp.py "$T/games/g$i.nsp" "$T/keys" 0100abcd5678${i}000 "0=$nm|Pub|-" "6=$nm|Pub|-" >/dev/null; i=$((i+1)); done
for st in 1 2; do
  seed eden "{'menuStyle': $st}"
  pic "longword_home_s$st" home 30
  pic "longword_all_s$st" all 30
done
REF=${REF:-C:/ALL/Coding/dockside/build/dev.exe}
if [ -f "$REF" ]; then
  rm -f "$T/games/g4.nsp" # (the one name that does not fit: drawn differently on purpose)
  for st in 1 2; do for v in home all; do
    seed eden "{'menuStyle': $st}"
    nsw "$EXE" --no-setup --shot $v "$(W "$T/shots/fit_${v}_s$st.png")" >/dev/null 2>&1
    nsw "$REF" --no-setup --shot $v "$(W "$T/shots/fit_${v}_s${st}_ref.png")" >/dev/null 2>&1
    expect "fitting names as REF draws them ($v, style $st)" "$(python -c "
import sys; from PIL import Image, ImageChops
a=Image.open(sys.argv[1]).convert('RGB'); b=Image.open(sys.argv[2]).convert('RGB')
print(ImageChops.difference(a,b).getbbox())" "$(W "$T/shots/fit_${v}_s$st.png")" "$(W "$T/shots/fit_${v}_s${st}_ref.png")")" "None"
  done; done
else
  echo "  (no REF build: the pixel comparison with 0.3.1 skipped)"
fi
echo "$fails failure(s)"
echo "pictures: $(W "$T/shots")"
exit $((fails > 0))
