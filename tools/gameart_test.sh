#!/bin/bash
# Pictures of games, offscreen (gameart.cpp; data.cpp, GameIconFile / SetGameImageFramed; ui.cpp,
# PcArtStart / GameImageRows / OpenGameFrame):
#   1. a program's tile from made-up Steam trees: the library cache in its layouts (librarycache\<appid>\,
#      \<appid>\<hash>\, flat <appid>_...), a second library, the image server (a file:// stand-in,
#      NSWHOME_STEAMCDN), the hero with the logo, and the program's own icon last; offline: "icon-retry"
#   2. from a made-up Epic install (%ProgramData%\Epic\...): the manifest, the catalog's tall box, the
#      launcher's address; addresses that are not the stores' image servers are never fetched
#   3. in the menu: a program titled as a console game shows that game's icon; the others get theirs
#      once listed (and the config says what made it); one left with "icon-retry" is tried again
#   4. "Cambiar imagen" for a console game and a program, in both menu styles and with "Identical" off:
#      framed on the square page, saved in the data folder (the dump is never touched), shown in its place;
#      "Restaurar la imagen original" gives the game's own back
#   5. an Epic game that needs the launcher starts through it; "Iniciar con" switches to the program
# Nothing is fetched from the network (offscreen runs refuse it) and nothing is started.
#   bash tools/gameart_test.sh
#   EXE=<program>   the build to test (default build/dev.exe)
#   T=<folder>      where to work (default: nswhome_gameart_test in the temporary directory; emptied first)
cd "$(dirname "$0")/.."
EXE=${EXE:-./build/dev.exe}
T=${T:-${TMPDIR:-/tmp}/nswhome_gameart_test}
rm -rf "$T"
mkdir -p "$T/data" "$T/appdata" "$T/empty" "$T/seq" "$T/shots" "$T/out" "$T/pd"
W() { cygpath -w "$1"; }
U() { echo "file:///$(cygpath -m "$1")"; }
export NSWHOME_DATA="$(W "$T/data")" NSWHOME_EMUDATA="$(W "$T/appdata")"
unset NSWHOME_LIVE DOCKSIDE_LIVE NSWHOME_LANGMISS NSWHOME_STEAMCDN NSWHOME_OFFLINE
CFG="$T/data/config.json"
nsw() { USERPROFILE="$(W "$T/empty")" LOCALAPPDATA="$(W "$T/empty")" ProgramFiles="$(W "$T/empty")" PROGRAMDATA="$(W "$T/pd")" "$@"; }
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails+1)); }
expect() { if [ "$2" = "$3" ]; then ok "$1: $3"; else bad "$1: wanted [$3], got [$2]"; fi; }
q() {
python - "$(W "$CFG")" "$1" <<'PY'
import io, json, sys
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', newline='\n')
c = json.load(open(sys.argv[1], encoding='utf-8'))
print(eval(sys.argv[2]))
PY
}
# px <png> <x> <y>: the pixel's colour; size <png>
px() { python -c "import sys; from PIL import Image; print(Image.open(sys.argv[1]).convert('RGB').getpixel((int(sys.argv[2]), int(sys.argv[3]))))" "$(W "$1")" "$2" "$3"; }
size() { python -c "import sys; from PIL import Image; print(Image.open(sys.argv[1]).size)" "$(W "$1")"; }
# near <what> <png> <x> <y> <r,g,b> [tolerance]: the pixel is that colour, give or take
near() {
    local got; got=$(px "$2" "$3" "$4" 2>/dev/null)
    if python -c "import sys; a=eval(sys.argv[1]); b=eval('('+sys.argv[2]+')'); sys.exit(0 if all(abs(x-y)<=int(sys.argv[3]) for x,y in zip(a,b)) else 1)" "$got" "$5" "${6:-12}"; then
        ok "$1: $got"; else bad "$1: wanted ~($5), got $got"; fi
}
# pcart <exe> <name>: the tile into out/<name>.png, "how<TAB>appid<TAB>epic url<TAB>auth" into REP
pcart() {
    rm -f "$T/out/$2.png" "$T/out/$2.txt"
    nsw "$EXE" --pcart "$(W "$1")" "$(W "$T/out/$2.png")" "$(W "$T/out/$2.txt")" || bad "$2: exit $?"
    REP=$(tr -d '\r' < "$T/out/$2.txt" | sed 's/^\xef\xbb\xbf//')
}
field() { echo "$REP" | cut -f"$1"; }
seq() { # seq <name> <state> <frames> <script>: last frame in shots/<name>.png, log in $T/<name>.log
    rm -rf "$T/seq"; mkdir -p "$T/seq"; rm -f "$T/data/debug.log"
    nsw "$EXE" --no-setup --log --shotseq "$2" "$(W "$T/seq")" "$3" "$4" >/dev/null 2>&1 || bad "$1: exit $?"
    cp "$(ls "$T/seq"/*.png | sort -V | tail -1)" "$T/shots/$1.png" 2>/dev/null
    if [ -f "$T/data/debug.log" ]; then tr -d '\r' < "$T/data/debug.log" > "$T/$1.log"; fi
}
# icons: every game's picture file as the menu has it, "<id>=<file name>" (none: "-"), one per line
icons() {
    rm -f "$T/icons.txt"
    seq dump "dumpicons:$(W "$T/icons.txt")" 2 "NOP@0"
    tr -d '\r' < "$T/icons.txt" | awk -F'\t' '{ n = $2; sub(/.*[\\\/]/, "", n); if (n == "") n = "-"; print $1 "=" n }'
}
icon_of() { icons | grep "^$1=" | cut -d= -f2; }

echo "making the stand-ins"
python - "$T" "$(W "$EXE")" <<'PY'
import base64, json, os, shutil, sys
from PIL import Image, ImageDraw
t, exe = sys.argv[1], sys.argv[2]
def img(path, size, colour, mode='RGB'):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.new(mode, size, colour).save(path)
def prog(path, real=True):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if real: shutil.copy(exe, path)   # a program with an icon (NSW-Home's own)
    else: open(path, 'wb').close()    # one with none
def acf(lib, appid, installdir, launcher):
    os.makedirs(os.path.join(lib, 'steamapps'), exist_ok=True)
    open(os.path.join(lib, 'steamapps', 'appmanifest_%d.acf' % appid), 'w').write(
        '"AppState"\n{\n\t"appid"\t\t"%d"\n\t"LauncherPath"\t\t"%s"\n\t"name"\t\t"%s"\n\t"installdir"\t\t"%s"\n'
        '\t"InstalledDepots"\n\t{\n\t\t"1"\n\t\t{\n\t\t\t"installdir"\t\t"elsewhere"\n\t\t}\n\t}\n}\n'
        % (appid, launcher.replace('\\', '\\\\'), installdir, installdir))
steam = os.path.join(t, 'steam')
cache = os.path.join(steam, 'appcache', 'librarycache')
launcher = os.path.join(steam, 'steam.exe').replace('/', '\\')
open(os.path.join(t, 'empty', 'x'), 'w').close()
os.makedirs(steam, exist_ok=True); open(launcher, 'w').close()
games = {100: 'Alpha Game', 200: 'Beta', 300: 'Gamma', 400: 'Delta', 500: 'Epsilon', 600: 'Zeta', 800: 'Cuphead'}
for appid, d in games.items():
    acf(steam, appid, d, launcher)
    prog(os.path.join(steam, 'steamapps', 'common', d, 'Game.exe'))
img(os.path.join(cache, '100', 'library_600x900.jpg'), (600, 900), (200, 30, 30))      # this Steam's layout
img(os.path.join(cache, '100', 'header.jpg'), (460, 215), (0, 0, 255))                 # (not taken: the capsule is)
img(os.path.join(cache, '200', '0a1b2c3d', 'library_600x900.jpg'), (600, 900), (30, 160, 30))  # under a hash
img(os.path.join(cache, '300_library_600x900.jpg'), (600, 900), (30, 30, 200))       # the older flat layout
img(os.path.join(t, 'cdn', '400', 'library_600x900.jpg'), (600, 900), (230, 200, 20)) # only on the "server"
img(os.path.join(cache, '500', 'library_hero.jpg'), (1920, 620), (120, 40, 160))     # no capsule: hero + logo
logo = Image.new('RGBA', (640, 360), (0, 0, 0, 0)); ImageDraw.Draw(logo).rectangle((40, 60, 600, 300), fill=(255, 255, 255, 255))
logo.save(os.path.join(cache, '500', 'logo.png'))
# a second library, its manifest saying where Steam is
lib2 = os.path.join(t, 'lib2')
acf(lib2, 700, 'Eta', launcher)
prog(os.path.join(lib2, 'steamapps', 'common', 'Eta', 'bin', 'eta.exe'))
img(os.path.join(cache, '700', 'library_600x900.jpg'), (600, 900), (20, 200, 200))
# not a store's: a program with an icon, one with none
prog(os.path.join(t, 'plain', 'Tool.exe'))
prog(os.path.join(t, 'plain', 'Bare.exe'), real=False)
# Epic: two installs, the catalog as the launcher keeps it (base64 of a JSON list)
data = os.path.join(t, 'pd', 'Epic', 'EpicGamesLauncher', 'Data')
os.makedirs(os.path.join(data, 'Manifests'), exist_ok=True)
os.makedirs(os.path.join(data, 'Catalog'), exist_ok=True)
def item(name, ns, cat, auth):
    loc = os.path.join(t, 'epic', name)
    prog(os.path.join(loc, 'Binaries', name + '.exe'))
    json.dump({"FormatVersion": 0, "DisplayName": name, "InstallLocation": loc.replace('/', '\\'), "LaunchExecutable": "Binaries/%s.exe" % name,
               "CatalogNamespace": ns, "CatalogItemId": cat, "AppName": name + "App", "bRequiresAuth": auth},
              open(os.path.join(data, 'Manifests', cat.upper() + '.item'), 'w'), indent='\t')
item('Kappa', 'ns1', 'cat1', True)
item('Lambda', 'ns2', 'cat2', False)
img(os.path.join(t, 'epicimg', 'tall.jpg'), (1200, 1600), (250, 130, 20))
img(os.path.join(t, 'epicimg', 'thumb.png'), (400, 400), (0, 0, 0))
u = lambda p: 'file:///' + os.path.join(t, 'epicimg', p).replace('\\', '/')
cat = [{"id": "other", "namespace": "ns9", "keyImages": [{"type": "DieselGameBoxTall", "url": u('thumb.png')}]},
       {"id": "cat1", "namespace": "ns1", "title": "Kappa", "keyImages": [
           {"type": "Thumbnail", "url": u('thumb.png')}, {"type": "DieselGameBoxTall", "url": u('tall.jpg')}]},
       {"id": "cat2", "namespace": "ns2", "title": "Lambda", "keyImages": [
           {"type": "DieselGameBoxTall", "url": "https://evil.example.com/tall.jpg"},
           {"type": "DieselGameBox", "url": "http://cdn1.epicgames.com/wide.jpg"},
           {"type": "Thumbnail", "url": "https://cdn1.epicgames.com/a'b.jpg"}]}]
open(os.path.join(data, 'Catalog', 'catcache.bin'), 'w').write(base64.b64encode(json.dumps(cat).encode()).decode())
# the user's own pictures
img(os.path.join(t, 'pick', 'wide.png'), (800, 400), (255, 0, 255))
pick = Image.new('RGB', (400, 400), (0, 120, 255)); ImageDraw.Draw(pick).rectangle((0, 0, 199, 399), fill=(255, 140, 0))
pick.save(os.path.join(t, 'pick', 'halves.jpg'))
PY
python tools/make_fake_nsp.py "$T/games/Cuphead.nsp" "$T/keys" 0100f00000990000 "6=Cuphead|Studio MDHR" "0=Cuphead|Studio MDHR" >/dev/null || bad "make_fake_nsp"
SC="$T/steam/steamapps/common"

echo "1. Steam"
pcart "$SC/Alpha Game/Game.exe" alpha
expect "the library cache (librarycache\\<appid>\\)" "$(field 1) $(field 2)" "steam:100 100"
expect "a square tile" "$(size "$T/out/alpha.png")" "(512, 512)"
near "the capsule whole in the middle" "$T/out/alpha.png" 256 256 "200,30,30"
near "the sides: the capsule itself, darkened" "$T/out/alpha.png" 20 256 "124,19,19" 30
pcart "$SC/Beta/Game.exe" beta
expect "under a hash" "$(field 1)" "steam:200"
near "its picture" "$T/out/beta.png" 256 256 "30,160,30"
pcart "$SC/Gamma/Game.exe" gamma
expect "the flat layout" "$(field 1)" "steam:300"
near "its picture" "$T/out/gamma.png" 256 256 "30,30,200"
NSWHOME_STEAMCDN="$(U "$T/cdn")" pcart "$SC/Delta/Game.exe" delta
expect "not on this PC: from the image server" "$(field 1)" "steam:400"
near "its picture" "$T/out/delta.png" 256 256 "230,200,20"
expect "nothing left behind of the download" "$(ls "$T/data/icons/fetch" 2>/dev/null | wc -l)" "0"
pcart "$SC/Epsilon/Game.exe" epsilon
expect "the hero with the logo" "$(field 1)" "steam:500"
near "the hero fills the tile" "$T/out/epsilon.png" 256 60 "120,40,160"
near "the logo over its lower part" "$T/out/epsilon.png" 256 384 "255,255,255" 20
NSWHOME_STEAMCDN="$(U "$T/cdn")" pcart "$SC/Zeta/Game.exe" zeta
expect "nothing anywhere: the program's own icon" "$(field 1)" "icon"
NSWHOME_OFFLINE=1 pcart "$SC/Zeta/Game.exe" zeta_off
expect "offline: the icon, to be tried again" "$(field 1)" "icon-retry"
pcart "$T/lib2/steamapps/common/Eta/bin/eta.exe" eta
expect "a second library: Steam found by the manifest's LauncherPath" "$(field 1)" "steam:700"
near "its picture" "$T/out/eta.png" 256 256 "20,200,200"

echo "2. Epic, and programs of no store"
pcart "$T/epic/Kappa/Binaries/Kappa.exe" kappa
expect "the catalog's tall box" "$(field 1)" "epic:cat1"
near "its picture" "$T/out/kappa.png" 256 256 "250,130,20"
expect "the launcher's address" "$(field 3)" "com.epicgames.launcher://apps/ns1%3Acat1%3AKappaApp?action=launch&silent=true"
expect "it needs the launcher" "$(field 4)" "1"
pcart "$T/epic/Lambda/Binaries/Lambda.exe" lambda
expect "other hosts, plain http and odd characters never fetched: its icon" "$(field 1) $(field 4)" "icon 0"
pcart "$T/plain/Tool.exe" tool
expect "no store: its icon" "$(field 1)" "icon"
expect "a square tile" "$(size "$T/out/tool.png")" "(512, 512)"
near "the icon's ground in the corner (its own colour, dark)" "$T/out/tool.png" 4 4 "40,40,40" 40
pcart "$T/plain/Bare.exe" bare
expect "no icon at all: no picture (never a stock one)" "$(field 1) $([ -f "$T/out/bare.png" ] && echo made || echo none)" " none"

echo "3. in the menu"
python - "$T" <<'PY'
import json, os, sys
from PIL import Image
t = sys.argv[1]
sc = os.path.join(t, 'steam', 'steamapps', 'common')
pc = lambda n, exe, name, **kw: dict({"id": "pc:%016x" % n, "exe": exe.replace('/', '\\'), "name": name}, **kw)
c = {"setupDone": True, "friendsAsked": True, "emuIdent": 1, "menuStyle": 1, "identical": True, "sounds": False,
     "currentUser": 0, "users": [{"id": "0123456789abcdef0123456789abcdef", "name": "Ana"}],
     "console": {"system.language": "EUes"}, "ownKeys": os.path.join(t, 'keys'),
     "gameDirs": [os.path.join(t, 'games')], "emulators": {}, "played": {},
     "pcGames": [pc(0xa1, os.path.join(sc, 'Cuphead', 'Game.exe'), "Cuphead™"),
                 pc(0xa2, os.path.join(sc, 'Alpha Game', 'Game.exe'), "Alpha Game"),
                 pc(0xa3, os.path.join(t, 'epic', 'Kappa', 'Binaries', 'Kappa.exe'), "Kappa"),
                 pc(0xa4, os.path.join(sc, 'Zeta', 'Game.exe'), "Zeta"),
                 pc(0xa5, os.path.join(t, 'plain', 'Tool.exe'), "Grid cover",
                    art="steamgriddb:123:0123456789abcdef")]}
icons = os.path.join(t, 'data', 'icons')
os.makedirs(icons, exist_ok=True)
Image.new('RGB', (512, 512), (20, 30, 40)).save(os.path.join(icons, 'pc_00000000000000a5.png'))
Image.new('RGB', (512, 512), (40, 120, 200)).save(
    os.path.join(icons, 'pc_00000000000000a5_sgdb_0123456789abcdef.png'))
json.dump(c, open(os.path.join(t, 'data', 'config.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
PY
ICONS=$(icons)
echo "$ICONS" | sed 's/^/     /'
expect "the console game's own icon" "$(echo "$ICONS" | grep '^0100f00000990000=' | cut -d= -f2)" "0100f00000990000.jpg"
expect "a program titled as it (Cuphead™): that icon" "$(echo "$ICONS" | grep '^pc:00000000000000a1=' | cut -d= -f2)" "0100f00000990000.jpg"
expect "and no picture made for it" "$([ -f "$T/data/icons/pc_00000000000000a1.png" ] && echo made || echo none)" "none"
expect "a Steam program: its tile, once listed" "$(echo "$ICONS" | grep '^pc:00000000000000a2=' | cut -d= -f2)" "pc_00000000000000a2.png"
expect "an Epic program: its tile" "$(echo "$ICONS" | grep '^pc:00000000000000a3=' | cut -d= -f2)" "pc_00000000000000a3.png"
expect "a selected SteamGridDB cover uses its unique file" "$(echo "$ICONS" | grep '^pc:00000000000000a5=' | cut -d= -f2)" "pc_00000000000000a5_sgdb_0123456789abcdef.png"
near "the Steam tile is the capsule" "$T/data/icons/pc_00000000000000a2.png" 256 256 "200,30,30"
expect "what made each is kept" "$(q "[g.get('art') for g in c['pcGames']]")" "[None, 'steam:100', 'epic:cat1', 'icon-retry', 'steamgriddb:123:0123456789abcdef']"
seq home home 20 "NOP@0"
seq home2 home-2 30 "NOP@0"
if nsw "$EXE" --no-setup --shot sc-options-busy-2 "$(W "$T/shots/options_busy.png")" >/dev/null 2>&1 &&
   [ -s "$T/shots/options_busy.png" ]; then
    ok "a busy overlay on a Switch 2 game's options renders"
else
    bad "a busy overlay on a Switch 2 game's options renders"
fi
NSWHOME_STEAMCDN="$(U "$T/cdn")" seq retry home 5 "NOP@0"
expect "offline before: tried again at the next start" "$(q "c['pcGames'][3].get('art')")" "icon"
mkdir -p "$T/cdn/600" && cp "$T/out/alpha.png" "$T/cdn/600/library_600x900.jpg"
python - "$(W "$CFG")" <<'PY'
import json, sys
c = json.load(open(sys.argv[1], encoding='utf-8')); c['pcGames'][3]['art'] = 'icon-retry'
json.dump(c, open(sys.argv[1], 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
PY
NSWHOME_STEAMCDN="$(U "$T/cdn")" seq retry2 home 5 "NOP@0"
expect "and when the server has it, its picture" "$(q "c['pcGames'][3].get('art')")" "steam:600"

echo "4. Cambiar imagen / Restaurar la imagen original"
n_of() { icons | grep -n "^$1=" | cut -d: -f1 | head -1; }
CON=$(( $(n_of 0100f00000990000) - 1 )); ALPHA=$(( $(n_of pc:00000000000000a2) - 1 ))
DUMPBEFORE=$(md5sum "$T/games/Cuphead.nsp" | cut -c1-32)
seq frame "gameimg:$(W "$T/pick/halves.jpg")+options-pic:$CON" 30 "A@10"
seq pic_console "gameimg:$(W "$T/pick/halves.jpg")+options-pic:$CON" 50 "A@10,A@36"
USERCON="$T/data/icons/user_0100f00000990000.jpg"
expect "saved in the data folder, square as the console's" "$(size "$USERCON" 2>&1)" "(256, 256)"
near "framed as chosen (the middle of the picture: both halves)" "$USERCON" 64 128 "255,140,0" 30
near "..." "$USERCON" 192 128 "0,120,255" 30
expect "the dump is not touched" "$(md5sum "$T/games/Cuphead.nsp" | cut -c1-32)" "$DUMPBEFORE"
ICONS=$(icons)
expect "the game shows it" "$(echo "$ICONS" | grep '^0100f00000990000=' | cut -d= -f2)" "user_0100f00000990000.jpg"
expect "and so does the program of the same title" "$(echo "$ICONS" | grep '^pc:00000000000000a1=' | cut -d= -f2)" "user_0100f00000990000.jpg"
seq home_custom home 20 "NOP@0"
# (the second console's pages come in after a fade and a pause: the framing page is there by frame 90)
seq pic_pc2 "gameimg:$(W "$T/pick/wide.png")+options-pic:$ALPHA-2" 130 "A@10,A@100"
expect "a program, the second console's style" "$(icon_of pc:00000000000000a2)" "user_pc_00000000000000a2.jpg"
near "a wide picture cut to fill the square" "$T/data/icons/user_pc_00000000000000a2.jpg" 128 128 "255,0,255" 30
expect "its own tile is kept, to go back to" "$([ -f "$T/data/icons/pc_00000000000000a2.png" ] && echo kept)" "kept"
seq restore_pc "options-restore:$ALPHA" 30 "A@10"
expect "Restaurar: the program's own tile again" "$(icon_of pc:00000000000000a2)" "pc_00000000000000a2.png"
expect "the picture of the user's is gone" "$([ -f "$T/data/icons/user_pc_00000000000000a2.jpg" ] && echo there || echo gone)" "gone"
python - "$(W "$CFG")" <<'PY'
import json, sys
c = json.load(open(sys.argv[1], encoding='utf-8')); c['identical'] = False
json.dump(c, open(sys.argv[1], 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
PY
seq restore_con "options-restore:$CON" 30 "A@10"
expect "Identical off: Restaurar for the console game" "$(icon_of 0100f00000990000)" "0100f00000990000.jpg"
seq pic_con_noid "gameimg:$(W "$T/pick/wide.png")+options-pic:$CON" 50 "A@10,A@36"
expect "Identical off: Cambiar imagen" "$(icon_of 0100f00000990000)" "user_0100f00000990000.jpg"
seq options_con "options-pic:$CON" 20 "NOP@0"

echo "5. an Epic game that needs its launcher"
# right <n>: presses to move the HOME cursor n tiles right, then A
right() { local r="" i=1; while [ $i -le $1 ]; do r="${r}RIGHT@$((14 + i * 6)),"; i=$((i + 1)); done; echo "${r}A@$((30 + $1 * 6))"; }
KAPPA=$(( $(n_of pc:00000000000000a3) - 1 ))
seq options_epic "options-pic:$KAPPA" 20 "NOP@0"
seq launch_epic home 200 "$(right $KAPPA)"
expect "through the launcher" "$(grep -a 'would launch' "$T/launch_epic.log" | sed 's/^.*would launch: //' | tail -1)" "com.epicgames.launcher://apps/ns1%3Acat1%3AKappaApp?action=launch&silent=true"
KAPPA=$(( $(n_of pc:00000000000000a3) - 1 ))
seq epic_direct "options-pic:$KAPPA" 30 "DOWN@10,A@16"
expect "Iniciar con: the program itself" "$(q "c['pcGames'][2].get('launcher')")" "direct"
KAPPA=$(( $(n_of pc:00000000000000a3) - 1 ))
seq launch_direct home 200 "$(right $KAPPA)"
expect "then it starts on its own" "$(grep -a 'would launch' "$T/launch_direct.log" | sed 's/^.*would launch: //' | tail -1)" "\"$(W "$T/epic/Kappa/Binaries/Kappa.exe")\""

echo
echo "pictures to look at: $T/shots"
if [ $fails -eq 0 ]; then echo "all passed"; else echo "$fails FAILED"; fi
exit $fails
