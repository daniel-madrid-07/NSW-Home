#!/bin/bash
# Checks unpacked games (GitHub issue #14) end to end and offscreen: folders that hold a dump taken
# out of its .nsp / .xci are found in the game folders and shown as one game each (data.cpp,
# FindLoose / ReadLoose; nsw.cpp, ReadTitleFiles / ReadNacp / NpdmTitleId), their inner files are
# not listed, a title there both packed and unpacked is listed once, and each emulator is given
# what it opens, or the game is refused with the reason (EmuOpensPacked, PackedHolds):
#   cmd //c build.bat dev && bash tools/loose_test.sh
# Everything is made here, in a folder of the temporary directory, by tools/make_fake_loose.py
# (made-up code files, main.npdm, NACP, icons and NCAs; a made-up header key). The "emulators"
# are empty program files, NSW-Home runs on a data folder of its own, and no emulator is ever
# started (an offscreen run only logs the command it would run).
#   EXE=<program>   the build to test (default build/dev.exe)
#   T=<folder>      where to work (default: nswhome_loose_test in the temporary directory; it is
#                   emptied first). The pictures to look at are left in <folder>/shots.
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
T=${T:-${TMPDIR:-/tmp}/nswhome_loose_test}
rm -rf "$T"
mkdir -p "$T/data" "$T/appdata" "$T/shots" "$T/seq" "$T/empty"
W() { cygpath -w "$1"; }
export NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/appdata")"
unset NSWHOME_LIVE DOCKSIDE_LIVE NSWHOME_LANGMISS
nsw() { USERPROFILE="$(W "$T/empty")" LOCALAPPDATA="$(W "$T/empty")" ProgramFiles="$(W "$T/empty")" "$@"; }
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails+1)); }
expect() { if [ "$2" = "$3" ]; then ok "$1: $3"; else bad "$1: wanted [$3], got [$2]"; fi; }
has() { if echo "$2" | grep -qF -- "$3"; then ok "$1: $3"; else bad "$1: wanted [$3] in [$2]"; fi; }
hasnot() { if echo "$2" | grep -qF -- "$3"; then bad "$1: [$3] in [$2]"; else ok "$1"; fi; }

python tools/make_fake_loose.py "$T/set" "$T/keys" || { echo "make_fake_loose.py failed"; exit 1; }
CODE=0100f000000c0000; SPLIT=0100f000000d0000; ROMFSFILE=0100f000000e0000; NCAS=0100f000000f0000
DUP=0100f00000100000; ZETA=0100f00000110000; UPD=0100f00000120800; BASE=0100f00000120000
INNER=0100f00000130000; DEEP=0100f00000140000; NAMED=0100f00000150000; INNERNSP=0100f00000160000

KINDS="ryujinx ryubing eden yuzu lichii"
for k in $KINDS; do mkdir -p "$T/emu/$k"; : > "$T/emu/$k/$k.exe"; done
mkdir -p "$T/appdata/Ryujinx/system"
echo '{"game_dirs": []}' > "$T/appdata/Ryujinx/Config.json"

# conf <game folder below $T> <emulators, the first is the default>; KEYS=no: no keys folder.
conf() {
python - "$(W "$T")" "${KEYS:-yes}" "$@" <<'PY'
import json, os, sys
t, keys, folder, emus = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4].split(',')
exe = lambda k: os.path.join(t, "emu", k, k + ".exe")
c = {"dark": False, "setupDone": True, "friendsAsked": True, "emuIdent": 1, "menuStyle": 1, "currentUser": 0,
     "defaultEmu": emus[0],
     "users": [{"id": "00000000000000010000000000000000", "name": "Tester", "friendCode": "123456789012"}],
     "ownKeys": os.path.join(t, "keys") if keys == "yes" else os.path.join(t, "empty"),
     "gameDirs": [os.path.join(t, *folder.split('/'))],
     "emulators": {e: exe(e) for e in emus},
     "perGame": {}, "console": {"system.language": "EUes"}, "played": {}}
json.dump(c, open(os.path.join(t, "data", "config.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
PY
}
# start: presses A on the first game (PRE="RIGHT@4," start: the second); prints the command
# NSW-Home would have run, or nothing. What was said on screen goes to $T/say.log (said).
start() {
    rm -rf "$T/data/debug.log" "$T/seq" "$T/say.log"; mkdir -p "$T/seq"
    NSWHOME_A11Y_LOG="$(W "$T/say.log")" nsw "$EXE" --no-setup --log --shotseq "a11y:tts=on:home" "$(W "$T/seq")" 150 "${PRE}A@12" || bad "start: exit $?"
    cp "$(ls "$T/seq"/*.png | tail -1)" "$T/seq.png"
    grep -a "would launch" "$T/data/debug.log" 2>/dev/null | sed 's/^.*would launch: //' | tr -d '\r' | tail -1
}
said() { cut -f4- "$T/say.log" 2>/dev/null | tr -d '\r'; }
keep() { cp "$T/seq.png" "$T/shots/$1.png"; }
# game <title id>: "<name> (<title id>)" as the game's options say it; "none" when it is not listed.
game() {
    rm -f "$T/rows.txt"
    nsw "$EXE" --no-setup --shot "dumpoptions+$1:$(W "$T/rows.txt")" "$(W "$T/seq.png")" >/dev/null 2>&1
    if [ -s "$T/rows.txt" ]; then grep -a "^# " "$T/rows.txt" | head -1 | sed 's/^# //; s/ with .*$//' | tr -d '\r'; else echo none; fi
}
# The note under an emulator's row for that game: note <title id> <emulator id> <row label>
note() {
    rm -f "$T/rows.txt"
    nsw "$EXE" --no-setup --shot "dumpoptions+$1+$2:$(W "$T/rows.txt")" "$(W "$T/seq.png")" >/dev/null 2>&1
python - "$(W "$T/rows.txt")" "$3" <<'PY'
import io, sys
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', newline='\n')
try:
    lines = open(sys.argv[1], encoding='utf-8-sig').readlines()
except OSError:
    lines = []
for line in lines:
    f = line.rstrip('\r\n').split('\t')
    if len(f) > 8 and f[2] == sys.argv[2]:
        print(f[8] or '(no note)')
        break
else:
    print('(no such row)')
PY
}

echo "1. the unpacked games of a game folder are found and read"
conf set ryujinx
nsw "$EXE" --no-setup --shot home "$(W "$T/shots/library.png")"; expect "search: exit code" "$?" "0"
expect "code in the folder, its NACP and icons beside it" "$(game $CODE)" "Code ES ($CODE)"
if [ -s "$T/data/icons/$CODE.jpg" ] && grep -aq "ICON-Spanish" "$T/data/icons/$CODE.jpg"; then ok "... the icon of the menu's language"; else bad "no Spanish icon of $CODE"; fi
expect "exefs\\ and romfs\\, the NACP in control\\" "$(game $SPLIT)" "Split ES ($SPLIT)"
expect "<Game>\base\exefs with no NACP: named after <Game>" "$(game 0100f00000170000)" "MarioTennisFever_v1.1.1 (0100f00000170000)"
expect "a RomFS file and no NACP: the folder's name, the id from main.npdm" "$(game $ROMFSFILE)" "RomFS File ($ROMFSFILE)"
expect "a folder of NCAs: read from the NCAs" "$(game $NCAS)" "Nca ES ($NCAS)"
if [ -s "$T/data/icons/$NCAS.jpg" ]; then ok "... with its icon"; else bad "no icon of $NCAS"; fi
expect "an unpacked update is not a game" "$(game $UPD)" "none"
expect "... its game is" "$(game $BASE)" "Base ($BASE)"
expect "an unpacked game's inner files are not listed (a dump inside it)" "$(game $INNERNSP)" "none"
expect "... the folder is the game" "$(game $INNER)" "Holder ES ($INNER)"
expect "below the depth searched: not found" "$(game $DEEP)" "none"
expect "a broken main.npdm: the id written in the folder's name" "$(game $NAMED)" "Named [0100F00000150000] ($NAMED)"
hasnot "the unpacked games are not cached as files" "$(cat "$T/data/library.json")" "code only"
has "... the dumps are" "$(cat "$T/data/library.json")" "dup.nsp"

echo "2. a title both packed and unpacked is one game: the dump"
conf set/dup ryujinx
expect "the first game is the .nsp" "$(start | grep -o 'Dup.nsp')" "Dup.nsp"
expect "the second is the next game, not the unpacked copy" "$(PRE="RIGHT@4," start | grep -o 'Zeta')" "Zeta"

echo "3. what each emulator is given"
conf set/code ryujinx
has "Ryujinx: the folder that holds main, last" "$(start)" "--fullscreen \"$(W "$T/set/code/Code Only")\""
conf set/code ryubing
has "Ryubing: the same" "$(start)" "--fullscreen \"$(W "$T/set/code/Code Only")\""
conf set/code eden
has "Eden: -g <folder>\\main" "$(start)" "-g \"$(W "$T/set/code/Code Only")\\main\""
conf set/code yuzu
has "yuzu: the same" "$(start)" "-g \"$(W "$T/set/code/Code Only")\\main\""
conf set/ncas ryujinx
has "a folder of NCAs, Ryujinx: the program NCA" "$(start)" "\"$(W "$T/set/ncas/Nca Game")\\fedcba9876543210fedcba9876543210.nca\""
conf set/ncas eden
has "... Eden: the program NCA" "$(start)" "-g \"$(W "$T/set/ncas/Nca Game")\\fedcba9876543210fedcba9876543210.nca\""
conf set/romfsfile ryujinx
has "a RomFS file, Ryujinx: the folder" "$(start)" "--fullscreen \"$(W "$T/set/romfsfile/RomFS File")\""
conf set/split lichii
has "exefs\\ + romfs\\, Lichii (not known): let try, -g <exefs>\\main" "$(start)" "-g \"$(W "$T/set/split/Split Game")\\exefs\\main\""

echo "4. an emulator known not to read the game's RomFS: refused, and why"
conf set/split ryujinx
expect "romfs\\ folder, Ryujinx: not started" "$(start)" ""
has "... why" "$(said)" "Ryujinx no lee la RomFS de un juego descomprimido en una carpeta (romfs)."
keep refused_romfsdir_ryujinx
conf set/split eden
expect "romfs\\ folder, Eden: not started" "$(start)" ""
conf set/romfsfile eden
expect "a RomFS file, Eden: not started" "$(start)" ""
has "... why" "$(said)" "Eden no lee la RomFS de un juego descomprimido."
keep refused_romfsfile_eden
conf set/split ryujinx,lichii
expect "Ryujinx the default, Lichii there: asked first, nothing started" "$(start)" ""
has "... offered" "$(said)" "Lichii"
conf set/split ryujinx,eden,lichii
expect "the note under Ryujinx's row" "$(note $SPLIT lichii Ryujinx)" "Ryujinx no lee la RomFS de un juego descomprimido en una carpeta (romfs)."
expect "... under Lichii's" "$(note $SPLIT lichii Lichii)" "(no note)"
conf set ryujinx,eden,lichii
expect "code only: no note under Eden's" "$(note $CODE lichii Eden)" "(no note)"

echo "5. without keys"
KEYS=no conf set/ncas ryujinx
expect "a folder of NCAs without keys, no NACP or id in its name: not listed" "$(start)" ""
KEYS=no conf set/ncakeyless ryujinx
has "... with a title id in its name: listed, started with the biggest NCA" "$(start)" "\"$(W "$T/set/ncakeyless/Keyless [0100F00000170000]")\\33333333333333333333333333333333.nca\""
KEYS=no conf set/ncadlc ryujinx
expect "a bare DLC folder of NCAs without keys: not listed" "$(start)" ""
KEYS=no conf set/code ryujinx
expect "code and NACP need no keys" "$(game $CODE)" "Code ES ($CODE)"
conf set/ncabad ryujinx
expect "NCAs that are no game, with keys: not listed" "$(start)" ""
conf set/firmware ryujinx
expect "70 NCAs (system contents): not listed" "$(start)" ""

echo "5b. folders that are not unpacked games"
conf set/stray ryujinx
expect "a stray .nca beside a folder of dumps: the dumps are still found" "$(game 0100f00000180000)" "Zelda ES (0100f00000180000)"
expect "... and that folder is no game" "$(game 0100f00000171000)" "none"
conf set/mods ryujinx
expect "an emulator's dump\\<id>\\exefs: no game" "$(game 0100f00000190000)" "none"
expect "atmosphere contents\\<id>\\exefs: no game" "$(game 0100f000001b0000)" "none"
conf set/mods/load ryujinx
expect "a mod in load\\<id>\\<mod>\\exefs: no game" "$(game 0100f000001a0000)" "none"
conf set/iconpick ryujinx
expect "a NACP without icon_*.dat" "$(game 0100f000001c0000)" "Pick ES (0100f000001c0000)"
if grep -aq "ICON-PICKED" "$T/data/icons/0100f000001c0000.jpg" 2>/dev/null; then ok "... the icon is icon.jpg, not another picture"; else bad "wrong icon for 0100f000001c0000"; fi
conf "set/romfsfile/RomFS File/" ryujinx
expect "the game folder itself is the game, written with a final backslash" "$(game $ROMFSFILE)" "RomFS File ($ROMFSFILE)"

echo "6. every new text has a translation"
export NSWHOME_LANGMISS="$(W "$T/missing.txt")"
conf set/split ryujinx; rm -rf "$T/seq"; mkdir -p "$T/seq"
nsw "$EXE" --no-setup --shotseq "lang:USen:home" "$(W "$T/seq")" 150 "A@12" >/dev/null 2>&1
cp "$(ls "$T/seq"/*.png | tail -1)" "$T/shots/en_refused.png"
conf set/romfsfile eden; rm -rf "$T/seq"; mkdir -p "$T/seq"
nsw "$EXE" --no-setup --shotseq "lang:USen:home" "$(W "$T/seq")" 150 "A@12" >/dev/null 2>&1
cp "$(ls "$T/seq"/*.png | tail -1)" "$T/shots/en_refused_eden.png"
unset NSWHOME_LANGMISS
if [ -f "$T/missing.txt" ]; then
  expect "texts drawn with no line in the table" "$(grep -a -i -E "RomFS|descomprimido" "$T/missing.txt")" ""
else
  ok "nothing drawn was missing from the table"
fi

echo
echo "pictures: $(W "$T/shots")"
[ $fails = 0 ] && echo "ALL OK" || echo "FAILURES: $fails"
exit $fails
