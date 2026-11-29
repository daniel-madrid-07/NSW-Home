# Builds the stand-in unpacked games for tools/loose_test.sh: folders laid out the way dumps are
# when they are taken out of their .nsp / .xci. Nothing of a real game is in them: the code files
# are filler, main.npdm is a "META" header with an ACI0 part carrying only a program id, and the
# NACP, icons and NCAs come from make_fake_nsp.py (its made-up header key, written to <keys dir>).
#   make_fake_loose.py <out dir> <keys dir>
# Layouts made (one folder per game, below <out dir>):
#   code/Code Only/            main, main.npdm, rtld, sdk, subsdk0, control.nacp, icon_*.dat
#   split/Split Game/          exefs/ (main, main.npdm...), romfs/ (a file), control/control.nacp
#   romfsfile/RomFS File/      main, main.npdm, game.romfs; no NACP: named after its folder
#   ncas/Nca Game/             the control NCA and a program NCA, as an .nsp holds them
#   ncabad/No Game/            two NCAs that are neither (no control data): not a game
#   dup/                       Dup.nsp, and the same title unpacked (Dup Unpacked/), and
#                              Zeta/ (an unpacked game after it)
#   update/Upd/                an unpacked update (program id ending in 800): not a game
#   firmware/Fw/               70 NCAs: system contents, never read
#   inner/Holder/              an unpacked game with a dump inside it: the dump is not listed
#   deep/a/b/c/Deep/           an unpacked game below the depth searched: not found
#   named/Named [0100F00000150000]/   main + main.npdm with no id (a broken npdm): the id from the name
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fake_nsp as nsp  # noqa: E402

CODE = 0x0100F000000C0000
SPLIT = 0x0100F000000D0000
ROMFSFILE = 0x0100F000000E0000
NCAS = 0x0100F000000F0000
DUP = 0x0100F00000100000
ZETA = 0x0100F00000110000
UPD = 0x0100F00000120800
INNER = 0x0100F00000130000
DEEP = 0x0100F00000140000


def npdm(tid):
    """A main.npdm: the "META" header (0x80 bytes), then the ACI0 part with the program id at 0x10."""
    meta = bytearray(0x80)
    meta[0:4] = b'META'
    aci = bytearray(0x40)
    aci[0:4] = b'ACI0'
    struct.pack_into('<Q', aci, 0x10, tid)
    struct.pack_into('<II', meta, 0x70, 0x80, len(aci))
    return bytes(meta) + bytes(aci)


def nacp(titles):
    """control.nacp and its icons, taken out of make_fake_nsp's control NCA (same layout)."""
    body = nsp.control_nca(0, titles)
    romfs = body[0xc00:]
    meta_off, meta_len, data_off = struct.unpack_from('<QQQ', romfs, 0x38)
    files, p = {}, meta_off
    while p < meta_off + meta_len:
        _, _, off, size, _, nlen = struct.unpack_from('<IIQQII', romfs, p)
        name = romfs[p + 0x20:p + 0x20 + nlen].decode()
        files[name] = romfs[data_off + off:data_off + off + size]
        p += 0x20 + nlen + (-nlen % 4)
    return files


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def code(folder, tid, extra=()):
    put(os.path.join(folder, 'main'), b'NSO0' + bytes(0x100))
    put(os.path.join(folder, 'main.npdm'), npdm(tid) if tid is not None else b'not an npdm')
    for name in extra:
        put(os.path.join(folder, name), b'NSO0' + bytes(0x40))


def control(folder, titles):
    for name, body in nacp(titles).items():
        put(os.path.join(folder, name), body)


def program_nca(tid, size=0x20000):
    """An NCA header of content type Program and no sections, padded out (the biggest NCA)."""
    h = bytearray(0xc00)
    h[0x200:0x204] = b'NCA3'
    h[0x205] = 0
    struct.pack_into('<Q', h, 0x210, tid)
    return nsp.xts(bytes(h[:0x400]), 0) + nsp.xts(bytes(h[0x400:]), 2) + bytes(size)


def main():
    out, keys = sys.argv[1], sys.argv[2]
    nsp.write_keys(keys)

    g = os.path.join(out, 'code', 'Code Only')
    code(g, CODE, ['rtld', 'sdk', 'subsdk0'])
    control(g, ['0=Code EN|Pub Code', '6=Code ES|Pub Code ES'])

    g = os.path.join(out, 'split', 'Split Game')
    code(os.path.join(g, 'exefs'), SPLIT, ['rtld', 'sdk'])
    put(os.path.join(g, 'romfs', 'data', 'file.bin'), b'x' * 64)
    control(os.path.join(g, 'control'), ['0=Split EN|Pub Split|-', '6=Split ES|Pub Split ES|-'])

    # The layout from issue #14: <Game>\base\exefs + romfs, no NACP anywhere.
    g = os.path.join(out, 'MarioTennisFever_v1.1.1', 'base')
    code(os.path.join(g, 'exefs'), 0x0100F00000170000, ['rtld', 'sdk'])
    put(os.path.join(g, 'romfs', '42'), b'x' * 64)

    g = os.path.join(out, 'romfsfile', 'RomFS File')
    code(g, ROMFSFILE)
    put(os.path.join(g, 'game.romfs'), bytes(0x200))

    g = os.path.join(out, 'ncas', 'Nca Game')
    put(os.path.join(g, '0123456789abcdef0123456789abcdef.nca'), nsp.control_nca(NCAS, ['6=Nca ES|Pub Nca', '0=Nca EN|Pub Nca EN']))
    put(os.path.join(g, 'fedcba9876543210fedcba9876543210.nca'), program_nca(NCAS))

    g = os.path.join(out, 'ncabad', 'No Game')
    put(os.path.join(g, '11111111111111111111111111111111.nca'), program_nca(NCAS, 0x100))
    put(os.path.join(g, '22222222222222222222222222222222.nca'), program_nca(NCAS, 0x200))

    d = os.path.join(out, 'dup')
    sys.argv = ['', os.path.join(d, 'Dup.nsp'), keys, '%016x' % DUP, '6=Dup ES|Pub Dup']
    nsp.main()
    code(os.path.join(d, 'Dup Unpacked'), DUP)
    control(os.path.join(d, 'Dup Unpacked'), ['6=Dup ES|Pub Dup'])
    code(os.path.join(d, 'Zeta'), ZETA)
    control(os.path.join(d, 'Zeta'), ['6=Zeta ES|Pub Zeta'])

    code(os.path.join(out, 'update', 'Upd'), UPD)
    code(os.path.join(out, 'update', 'Base'), UPD - 0x800)

    for i in range(70):
        put(os.path.join(out, 'firmware', 'Fw', '%032x.nca' % i), bytes(0xc00))

    g = os.path.join(out, 'inner', 'Holder')
    code(g, INNER)
    control(g, ['6=Holder ES|Pub Holder'])
    sys.argv = ['', os.path.join(g, 'Inner.nsp'), keys, '%016x' % 0x0100F00000160000, '6=Inner ES|Pub Inner']
    nsp.main()

    code(os.path.join(out, 'deep', 'a', 'b', 'c', 'Deep'), DEEP)
    code(os.path.join(out, 'named', 'Named [0100F00000150000]'), None)

    # Not games, or found as they were before: the review of #14.
    g = os.path.join(out, 'ncakeyless', 'Keyless [0100F00000170000]')
    put(os.path.join(g, '33333333333333333333333333333333.nca'), program_nca(0x0100F00000170000))
    put(os.path.join(out, 'ncadlc', 'Some DLC', '44444444444444444444444444444444.nca'), program_nca(0x0100F00000171001))
    put(os.path.join(out, 'stray', 'stray.nca'), program_nca(0x0100F00000171000, 0x100))
    sys.argv = ['', os.path.join(out, 'stray', 'Zelda', 'Zelda.nsp'), keys, '%016x' % 0x0100F00000180000, '6=Zelda ES|Pub Zelda']
    nsp.main()
    code(os.path.join(out, 'mods', 'dump', '0100F00000190000', 'exefs'), 0x0100F00000190000)
    code(os.path.join(out, 'mods', 'load', '0100F000001A0000', 'My Mod', 'exefs'), 0x0100F000001A0000)
    code(os.path.join(out, 'mods', 'contents', '0100F000001B0000', 'exefs'), 0x0100F000001B0000)
    g = os.path.join(out, 'iconpick', 'Pick')
    code(g, 0x0100F000001C0000)
    put(os.path.join(g, 'control.nacp'), nacp(['6=Pick ES|Pub Pick'])['control.nacp'])
    put(os.path.join(g, 'cover_back.png'), b'COVER-BACK' + bytes(32))
    put(os.path.join(g, 'icon.jpg'), b'ICON-PICKED' + bytes(32))


if __name__ == '__main__':
    main()
