"""Screens wider than 16:9 (issue #11): the checks of tools/ultrawide_test.sh.

    python tools/ultrawide_check.py same <a.png> <b.png>
        the two pictures are identical, pixel for pixel (16:9: this build and 0.3.0)
    python tools/ultrawide_check.py wide <shots folder> <WxH> <16:9 shots folder>
        the pictures of one wide size (home-2, home-1, settings-2, settings-1, user-2, all-2,
        launch-2, dialog-2 as <name>.png) against the same screens drawn 16:9 at the same scale
        (the 16:9 folder): ground across the whole width, the users' pictures round and
        in the screen's corner, the middle of the settings and user pages exactly as on
        16:9 (centred, nothing stretched), the launch screen black to both edges
    python tools/ultrawide_check.py point <WxH> <style 1|2> <home|all> <item> <fraction across>
        prints the pixel "x:y" of that item of the HOME row or the software grid, for PCLICK
    python tools/ultrawide_check.py click <frame.png> <WxH> <style 1|2> <home|all> <item> <other>
        a --shotseq frame taken after a PCLICK on item <item>: the focus outline is on
        that item and not on <other> (where it was), so the click landed on the item drawn there
    python tools/ultrawide_check.py region <wide.png> <WxH> <flat.png> <x0> <y0> <x1> <y1> <-1|0|1>
        a part of a wide picture, in layout units of the 16:9 space, against the same part
        of the screen drawn 16:9 at the same scale: kept with the screen's left edge (-1),
        centred (0) or with its right edge (1); at most a few pixels may differ by more than 8 levels
Each prints what it found and exits 1 on a failure.
"""
import sys
from PIL import Image

W, H = 1280.0, 720.0


def fit(size):
    pw, ph = (int(v) for v in size.split("x"))
    s = min(pw / W, ph / H)
    room = (pw / s - W) / 2
    if room < 8:
        room = 0
    return pw, ph, s, (pw - W * s) / 2, (ph - H * s) / 2, room


def px(size, x, y):
    _, _, s, ox, oy, _ = fit(size)
    return ox + x * s, oy + y * s


def load(p):
    return Image.open(p).convert("RGB")


def near(a, b, tol=6):
    return all(abs(x - y) <= tol for x, y in zip(a, b))


def same(a, b):
    A, B = load(a), load(b)
    if A.size != B.size:
        print("  sizes differ", A.size, B.size)
        return False
    if A.tobytes() == B.tobytes():
        return True
    diff = [(x, y) for y in range(0, A.height) for x in range(0, A.width, 1) if A.getpixel((x, y)) != B.getpixel((x, y))]
    xs, ys = [d[0] for d in diff], [d[1] for d in diff]
    print("  %d pixels differ, within x %d-%d y %d-%d" % (len(diff), min(xs), max(xs), min(ys), max(ys)))
    return False


def disc(img, x0, y0, x1, y1, colour, tol=10):
    """Bounding box of the pixels of one colour in a region (the users' pictures are flat grey)."""
    xs, ys = [], []
    for y in range(int(y0), int(y1)):
        for x in range(int(x0), int(x1)):
            if near(img.getpixel((x, y)), colour, tol):
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def wide(folder, size, ref):
    pw, ph, s, ox, oy, room = fit(size)
    ok = True

    def bad(msg):
        nonlocal ok
        ok = False
        print("  FAIL", msg)

    if room <= 0:
        bad("%s is not wider than 16:9" % size)
        return False
    print("  %s: %.2f px a unit, %.1f units beside the 16:9 space on each side" % (size, s, room))
    # 1. The ground reaches both edges: the first and last columns are the page's colour
    # (as in the middle of the top row), not black.
    for name in ("home-2", "home-1", "settings-2", "settings-1", "user-2", "all-2", "dialog-2"):
        img = load("%s/%s.png" % (folder, name))
        ground = img.getpixel((pw // 2, 2))
        for y in (2, ph // 2, ph - 3):
            for x in (0, 1, pw - 2, pw - 1):
                c = img.getpixel((x, y))
                if name.startswith(("home", "dialog")) and y == ph // 2:
                    continue  # the row of games runs off both edges there
                if c == (0, 0, 0) and ground != (0, 0, 0):
                    bad("%s: black at %d,%d (a bar beside the page)" % (name, x, y))
                    break
                if not near(c, ground, 3):
                    bad("%s: %s at %d,%d, the page is %s" % (name, c, x, y, ground))
                    break
    img = load("%s/launch-2.png" % folder)
    if any(img.getpixel((x, y)) != (0, 0, 0) for x in (0, pw // 4, pw - 1) for y in (0, ph // 2)):
        bad("launch-2: not black to the edges")
    # 2. The users' pictures are round (nothing stretched) and keep to the screen's corner:
    # home-2's first is centred 80 units from the screen's left edge, 76 down, 26.7 in radius.
    img = load("%s/home-2.png" % folder)
    cx, cy = (80 - room) * s + ox, 76 * s + oy
    r = 46 / 1.5 * s
    grey = img.getpixel((int(cx), int(cy)))
    box = disc(img, cx - r, cy - r, cx + r, cy + r, grey)
    if not box:
        bad("home-2: no user picture at %.0f,%.0f" % (cx, cy))
    else:
        bw, bh = box[2] - box[0], box[3] - box[1]
        aspect = bw / bh
        print("  home-2: user picture %dx%d px (aspect %.3f) centred at %.1f,%.1f (expected %.1f,%.1f)"
              % (bw, bh, aspect, (box[0] + box[2]) / 2, (box[1] + box[3]) / 2, cx, cy))
        if abs(aspect - 1) > 0.03:
            bad("home-2: the user picture is not round")
        if abs((box[0] + box[2]) / 2 - cx) > 2 or abs(bw - 80 / 1.5 * s) > 3:
            bad("home-2: the user picture is not where (or as large as) it should be")
    # 3. The middle of the settings and user pages, between the header's rule and the
    # footer's, is exactly the 16:9 picture: same scale, centred, nothing stretched.
    for name in ("settings-2", "settings-1", "user-2"):
        img, r16 = load("%s/%s.png" % (folder, name)), load("%s/%s.png" % (ref, name))
        if abs(r16.width / s - W) > 1:
            bad("%s: the 16:9 picture is %dx%d, not at %.2f px a unit" % (name, r16.width, r16.height, s))
            continue
        top, bottom = int(100 * s), int(640 * s)
        mid = img.crop((int(round(ox)), int(round(oy)) + top, int(round(ox)) + r16.width, int(round(oy)) + bottom))
        exp = r16.crop((0, top, r16.width, bottom))
        # Moved by a whole number of pixels, a rounded corner can come out a few levels
        # different in a handful of its edge pixels (the drawing's float rounding at the
        # new place): up to one in ten thousand pixels may differ. Anything moved,
        # scaled or stretched differs in a great many.
        a, b = mid.tobytes(), exp.tobytes()
        n = 0
        if a != b:
            n = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
        limit = mid.width * mid.height // 10000
        print("  %s: the middle (%dx%d px) against the 16:9 picture: %d pixels differ (at most %d may)"
              % (name, mid.width, mid.height, n, limit))
        if n > limit:
            bad("%s: the middle is not the 16:9 picture" % name)
    return ok


def where(size, style, screen, i):
    """Where item i of the software grid or of the HOME row (not scrolled) lies, in units."""
    room = fit(size)[5]
    if screen == "all":
        tile, gap, x0, y0 = (176.0, 20.0, 62.0, 118.0) if style == 1 else (158.67, 10.67, 169.33, 130.67)
        step = tile + gap
        extra = int(2 * room / step)
        cols = 6 + extra
        x0 -= extra * step / 2
        return x0 + (i % cols) * step, y0 + (i // cols) * step, tile
    tile = 256.0
    x0 = (106.0 if style == 2 else 100.0) - room
    step = tile + (22 / 1.5 if style == 2 else 14.0)
    return x0 + i * step, (200.0 if style == 2 else 192.0), tile


def point(size, style, screen, i, fx=0.5):
    """The pixel a PCLICK on item i uses: fx of the way across it, half way down."""
    x, y, tile = where(size, style, screen, i)
    p = px(size, x + tile * fx, y + tile / 2)
    return "%d:%d" % p


def click(frame, size, style, screen, item, other):
    pw, ph, s, ox, oy, room = fit(size)
    img = load(frame)
    ground = img.getpixel((pw // 2, 2))

    def ring(i):
        # Just outside the tile's top edge, at its middle: the focus outline crosses there.
        x, y, tile = where(size, style, screen, i)
        best = 0
        for d in (2.5, 4.0, 5.5):
            p = img.getpixel((int(ox + (x + tile / 2) * s), int(oy + (y - d) * s)))
            best = max(best, max(abs(a - b) for a, b in zip(p, ground)))
        return best

    on, off = ring(item), ring(other)
    print("  outline contrast %d on item %d (clicked), %d on item %d" % (on, item, off, other))
    return on > 40 and off < 20


def region(wide_png, size, flat_png, x0, y0, x1, y1, side):
    pw, ph, s, ox, oy, room = fit(size)
    img, ref = load(wide_png), load(flat_png)
    if abs(ref.width / s - W) > 1:
        print("  the 16:9 picture is %dx%d, not at %.2f px a unit" % (ref.width, ref.height, s))
        return False
    dx = ox + side * room * s
    box = [int(round(v * s)) for v in (x0, y0, x1, y1)]
    a = img.crop((box[0] + int(round(dx)), box[1] + int(round(oy)), box[2] + int(round(dx)), box[3] + int(round(oy))))
    b = ref.crop(tuple(box))
    A, B = a.tobytes(), b.tobytes()
    # (A few levels apart is the drawing's rounding at a place a whole number of pixels
    # further along, as on the users' round pictures under the notice; anything drawn in
    # another place differs by far more.)
    n = 0 if A == B else sum(1 for i in range(0, len(A), 3) if max(abs(A[i + k] - B[i + k]) for k in range(3)) > 8)
    limit = max(20, a.width * a.height // 1000)
    print("  %s, units %g-%g x %g-%g (%s): %d of %d pixels differ (at most %d may)"
          % (wide_png.replace("\\", "/").split("/")[-1], x0, x1, y0, y1,
             {-1: "left edge", 0: "centred", 1: "right edge"}[side], n, a.width * a.height, limit))
    return n <= limit


def main():
    what = sys.argv[1]
    if what == "same":
        ok = same(sys.argv[2], sys.argv[3])
    elif what == "wide":
        ok = wide(sys.argv[2], sys.argv[3], sys.argv[4])
    elif what == "point":
        print(point(sys.argv[2], int(sys.argv[3]), sys.argv[4], int(sys.argv[5]), float(sys.argv[6])))
        ok = True
    elif what == "click":
        ok = click(sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5], int(sys.argv[6]), int(sys.argv[7]))
    elif what == "region":
        ok = region(sys.argv[2], sys.argv[3], sys.argv[4], *(float(v) for v in sys.argv[5:9]), int(sys.argv[9]))
    else:
        raise SystemExit(__doc__)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
