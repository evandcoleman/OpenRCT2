"""Flat UI icons (toolbar, button, tab) drawn procedurally onto small palette-index canvases.

Style: a glyph is drawn in flat fills on a 20x20 grid (y down), then every glyph pixel gets a 1 px dark outline.
Sprites are placed at the widget's top-left (g1 offsets are the glyph bbox inside the widget canvas), matching how
the UI draws them: toolbar buttons 30x27 (TopToolbar), flat buttons 24x24, tabs 31x27.
"""
import math

from . import palette

RGB = {
    "line": (36, 40, 52), "white": (240, 240, 244), "grey": (168, 174, 188), "dgrey": (104, 110, 126),
    "green": (72, 176, 84), "dgreen": (40, 110, 54), "red": (214, 64, 54), "blue": (70, 134, 214),
    "dblue": (36, 80, 150), "yellow": (244, 204, 64), "orange": (232, 144, 52), "brown": (150, 100, 60),
    "skin": (232, 192, 152), "sand": (214, 188, 130),
}
C = {name: palette.nearest(rgb) for name, rgb in RGB.items()}


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[None] * w for _ in range(h)]

    def set(self, x, y, colour):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = colour

    def rect(self, x0, y0, x1, y1, colour):
        for y in range(int(y0), int(y1)):
            for x in range(int(x0), int(x1)):
                self.set(x, y, colour)

    def disc(self, cx, cy, r, colour):
        for y in range(self.h):
            for x in range(self.w):
                if (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r:
                    self.px[y][x] = colour

    def ring(self, cx, cy, r, width, colour):
        for y in range(self.h):
            for x in range(self.w):
                d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
                if r - width < d <= r:
                    self.px[y][x] = colour

    def poly(self, pts, colour):
        for y in range(self.h):
            for x in range(self.w):
                if _inside(pts, x + 0.5, y + 0.5):
                    self.px[y][x] = colour

    def line(self, x0, y0, x1, y1, colour, width=2.0):
        steps = int(max(abs(x1 - x0), abs(y1 - y0)) * 3) + 1
        for i in range(steps + 1):
            t = i / steps
            self.disc(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, width / 2, colour)

    def arc(self, cx, cy, r, a0, a1, colour, width=2.0):
        steps = max(8, int(abs(a1 - a0) * r))
        for i in range(steps + 1):
            a = a0 + (a1 - a0) * i / steps
            self.disc(cx + r * math.cos(a), cy + r * math.sin(a), width / 2, colour)

    def filled(self):
        return {(x, y) for y in range(self.h) for x in range(self.w) if self.px[y][x] is not None}


def _inside(pts, x, y):
    inside = False
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
        if (ay > y) != (by > y) and x < ax + (y - ay) / (by - ay) * (bx - ax):
            inside = not inside
    return inside


GLYPH_SIZE = 20


def _outlined(glyph):
    """Glyph canvas plus one dark pixel around it (grows by 1 px on every side)."""
    pad = Canvas(glyph.w + 2, glyph.h + 2)
    for (x, y) in glyph.filled():
        pad.px[y + 1][x + 1] = glyph.px[y][x]
    marks = []
    for y in range(pad.h):
        for x in range(pad.w):
            if pad.px[y][x] is None and any(
                    0 <= x + dx < pad.w and 0 <= y + dy < pad.h and pad.px[y + dy][x + dx] is not None
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1))):
                marks.append((x, y))
    for x, y in marks:
        pad.px[y][x] = C["line"]
    return pad


def place(draw, width, height, shift=0, disabled=False):
    """Render glyph function `draw(canvas)` centred on a width x height widget; returns the cropped sprite tuple."""
    g = Canvas(GLYPH_SIZE, GLYPH_SIZE)
    draw(g)
    if disabled:
        for y in range(g.h):
            for x in range(g.w):
                if g.px[y][x] is not None:
                    g.px[y][x] = C["grey"]
    o = _outlined(g)
    ox = (width - o.w) // 2 + shift
    oy = (height - o.h) // 2 + shift
    canvas = Canvas(width, height)
    for y in range(o.h):
        for x in range(o.w):
            if o.px[y][x] is not None:
                canvas.set(ox + x, oy + y, o.px[y][x])
    return crop(canvas)


def place_scaled(draw, width, height, scale):
    """Like place(), for a large widget (the title menu's 82 x 82 buttons): the glyph enlarged `scale` times with
    nearest-neighbour pixels, then outlined by one pixel."""
    g = Canvas(GLYPH_SIZE, GLYPH_SIZE)
    draw(g)
    big = Canvas(g.w * scale, g.h * scale)
    for y in range(big.h):
        for x in range(big.w):
            big.px[y][x] = g.px[y // scale][x // scale]
    o = _outlined(big)
    ox, oy = (width - o.w) // 2, (height - o.h) // 2
    canvas = Canvas(width, height)
    for y in range(o.h):
        for x in range(o.w):
            if o.px[y][x] is not None:
                canvas.set(ox + x, oy + y, o.px[y][x])
    return crop(canvas)


def small(draw, width, height):
    """A sprite exactly width x height for text and panel art: `draw(canvas)` fills the inside, the outline is the
    outer pixel ring. Its offsets are 0, so it sits at the draw position (an inline string sprite, a panel icon)."""
    inner = Canvas(width - 2, height - 2)
    draw(inner)
    return crop(_outlined(inner))


def crop(canvas):
    ys = [y for y in range(canvas.h) if any(v is not None for v in canvas.px[y])]
    if not ys:
        return [], 0, 0, 0, 0
    xs = [x for x in range(canvas.w) if any(canvas.px[y][x] is not None for y in ys)]
    x0, x1, y0, y1 = min(xs), max(xs), ys[0], ys[-1]
    return [canvas.px[y][x0:x1 + 1] for y in range(y0, y1 + 1)], x1 - x0 + 1, y1 - y0 + 1, x0, y0


# ---- glyphs (20x20) ---------------------------------------------------------------------------------------
def pause(c):
    c.rect(4, 3, 8, 17, C["white"]); c.rect(12, 3, 16, 17, C["white"])


def play(c):
    c.poly([(5, 3), (17, 10), (5, 17)], C["green"])


def prev_arrow(c):
    c.poly([(14, 3), (5, 10), (14, 17)], C["white"])


def next_arrow(c):
    c.poly([(6, 3), (15, 10), (6, 17)], C["white"])


def floppy(c):
    c.rect(3, 3, 17, 17, C["blue"]); c.rect(6, 3, 14, 8, C["white"]); c.rect(6, 11, 14, 17, C["grey"])
    c.rect(11, 4, 13, 7, C["dblue"])


def magnifier(c, sign=None, colour="white"):
    c.arc(8.5, 8.5, 5.5, 0, 2 * math.pi, C[colour], 2.2)
    c.line(12.5, 12.5, 17, 17, C["brown"], 3)
    if sign:
        c.line(6, 8.5, 11, 8.5, C["white"], 1.6)
    if sign == "+":
        c.line(8.5, 6, 8.5, 11, C["white"], 1.6)


def zoom_out(c):
    magnifier(c, "-")


def zoom_in(c):
    magnifier(c, "+")


def rotate(c):
    c.arc(10, 10, 6, math.radians(-60), math.radians(210), C["white"], 2.4)
    c.poly([(2, 9), (8, 9), (5, 14)], C["white"])


def mirror(c):
    c.line(10, 2, 10, 18, C["grey"], 1.6)
    c.poly([(8, 4), (8, 16), (1, 10)], C["white"]); c.poly([(12, 4), (12, 16), (19, 10)], C["grey"])


def land(c):
    c.poly([(1, 16), (8, 5), (12, 11), (14, 8), (19, 16)], C["green"]); c.rect(1, 16, 19, 19, C["brown"])


def water(c):
    c.poly([(10, 2), (16, 11), (16, 14), (13, 18), (7, 18), (4, 14), (4, 11)], C["blue"])
    c.disc(7.5, 13, 1.6, C["white"])


def tree(c, colour="green"):
    c.rect(9, 12, 11, 18, C["brown"]); c.disc(10, 8, 6, C[colour]); c.disc(7, 11, 3.5, C[colour])
    c.disc(13, 11, 3.5, C[colour])


def tree_cluster(c):
    c.rect(5, 12, 7, 18, C["brown"]); c.disc(6, 9, 4.5, C["dgreen"])
    c.rect(13, 10, 15, 17, C["brown"]); c.disc(14, 7, 4.5, C["green"])


def path_tile(c):
    c.poly([(10, 4), (19, 10), (10, 16), (1, 10)], C["grey"]); c.poly([(10, 7), (14, 10), (10, 13), (6, 10)], C["white"])


def person(c, hat=False, body="blue"):
    c.rect(5, 11, 15, 19, C[body]); c.disc(10, 7, 4, C["skin"])
    if hat:
        c.rect(5, 2, 15, 5, C["green"]); c.rect(7, 0, 13, 3, C["green"])


def staff(c):
    person(c, hat=True, body="dgreen")


def guests(c):
    person(c)


def paw(c, colour="white"):
    c.disc(10, 13.5, 4.2, C[colour]); c.disc(6.5, 12, 2.6, C[colour]); c.disc(13.5, 12, 2.6, C[colour])
    for x, y in ((3.5, 7.5), (7.5, 3.5), (12.5, 3.5), (16.5, 7.5)):
        c.disc(x, y, 2.1, C[colour])


def eye(c):
    c.poly([(1, 10), (6, 5), (14, 5), (19, 10), (14, 15), (6, 15)], C["white"]); c.disc(10, 10, 3.6, C["blue"])
    c.disc(10, 10, 1.6, C["line"])


def map_fold(c):
    c.poly([(2, 5), (7, 3), (13, 5), (18, 3), (18, 15), (13, 17), (7, 15), (2, 17)], C["sand"])
    c.line(7, 3.5, 7, 15.5, C["brown"], 1); c.line(13, 5, 13, 17, C["brown"], 1); c.disc(10, 10, 2, C["red"])


def park_gate(c):
    c.rect(2, 6, 5, 18, C["brown"]); c.rect(15, 6, 18, 18, C["brown"]); c.rect(1, 3, 19, 7, C["orange"])
    c.rect(6, 9, 14, 18, C["green"]); c.rect(9, 9, 11, 18, C["dgreen"])


def flag(c, colour="red"):
    c.rect(4, 2, 6, 18, C["grey"]); c.poly([(6, 3), (17, 6), (6, 11)], C[colour])


def coin(c, colour="yellow"):
    c.disc(10, 10, 7.5, C[colour]); c.disc(10, 10, 5, C["orange"])
    c.rect(9, 5, 11, 15, C["white"]); c.rect(7, 7, 13, 9, C["white"]); c.rect(7, 11, 13, 13, C["white"])


def finance(c):
    coin(c)


def graph(c):
    c.rect(2, 2, 4, 18, C["grey"]); c.rect(2, 16, 18, 18, C["grey"])
    c.rect(6, 10, 9, 16, C["blue"]); c.rect(10, 6, 13, 16, C["green"]); c.rect(14, 3, 17, 16, C["orange"])


def line_graph(c):
    c.rect(2, 2, 4, 18, C["grey"]); c.rect(2, 16, 18, 18, C["grey"])
    c.line(5, 14, 9, 9, C["green"], 2); c.line(9, 9, 12, 12, C["green"], 2); c.line(12, 12, 18, 4, C["green"], 2)


def star(c, colour="yellow"):
    pts = []
    for i in range(10):
        r = 9 if i % 2 == 0 else 4
        a = -math.pi / 2 + i * math.pi / 5
        pts.append((10 + r * math.cos(a), 10.5 + r * math.sin(a)))
    c.poly(pts, C[colour])


def wrench(c):
    c.line(6, 14, 15, 5, C["grey"], 3); c.disc(15.5, 4.5, 3.4, C["grey"]); c.disc(17, 3, 1.6, C["white"])
    c.disc(5, 15, 2.2, C["dgrey"])


def hammer(c):
    c.line(5, 15, 13, 7, C["brown"], 3); c.rect(10, 2, 19, 8, C["grey"])


def demolish(c):
    c.line(3, 3, 17, 17, C["red"], 3.4); c.line(17, 3, 3, 17, C["red"], 3.4)


def demolish_section(c):
    c.rect(2, 10, 18, 16, C["grey"]); c.line(5, 3, 15, 8, C["red"], 3)


def chain(c):
    for x in (3, 9, 15):
        c.ring(x + 2, 10, 3, 1.6, C["grey"])


def locate(c):
    c.ring(10, 10, 6.5, 2, C["white"]); c.rect(9, 1, 11, 6, C["white"]); c.rect(9, 14, 11, 19, C["white"])
    c.rect(1, 9, 6, 11, C["white"]); c.rect(14, 9, 19, 11, C["white"]); c.disc(10, 10, 1.6, C["red"])


def pencil(c):
    c.poly([(3, 17), (4, 12), (14, 2), (18, 6), (8, 16)], C["yellow"]); c.poly([(3, 17), (4, 12), (8, 16)], C["skin"])


def paintbrush(c):
    c.line(15, 3, 8, 10, C["brown"], 2.4); c.disc(6, 13, 3.6, C["blue"])


def pickup(c):
    c.poly([(10, 2), (16, 9), (12, 9), (12, 17), (8, 17), (8, 9), (4, 9)], C["white"])


def no_entry(c):
    c.disc(10, 10, 8, C["red"]); c.rect(4, 8.5, 16, 11.5, C["white"])


def dot(colour):
    def draw(c):
        c.disc(10, 10, 7.5, C[colour]); c.disc(7.5, 7.5, 2.2, C["white"])
    return draw


def toggle(c):
    c.rect(2, 6, 18, 14, C["grey"]); c.disc(14, 10, 4.5, C["green"])


def buy_land(c):
    c.poly([(1, 16), (10, 6), (19, 16)], C["green"]); flag(c, "yellow")


def award(c):
    star(c)


def wrench_mech(c):
    wrench(c)


def construct(c):
    hammer(c)


def clear_scenery(c):
    tree(c); c.line(3, 3, 17, 17, C["red"], 2.4); c.line(17, 3, 3, 17, C["red"], 2.4)


def resize_grip(c):
    for off in (4, 9, 14):
        c.line(off, 18, 18, off, C["dgrey"], 1.6)


def question(c):
    c.disc(10, 10, 8, C["blue"]); c.arc(10, 8, 3, math.radians(180), math.radians(400), C["white"], 2)
    c.rect(9, 12, 11, 14, C["white"]); c.rect(9, 15.5, 11, 17.5, C["white"])


def thoughts(c):
    c.disc(10, 8, 7, C["white"]); c.disc(4, 16, 1.8, C["white"]); c.disc(7, 14.5, 2.2, C["white"])


def gears(c):
    for cx, cy, r in ((7, 7, 4.5), (14, 13, 4)):
        c.disc(cx, cy, r + 1.5, C["grey"]); c.disc(cx, cy, 1.8, C["dgrey"])


def paint_can(c):
    c.rect(4, 7, 16, 17, C["blue"]); c.rect(4, 5, 16, 8, C["grey"]); c.line(10, 5, 15, 1, C["grey"], 1.4)


def timer(c):
    c.disc(10, 11, 7, C["white"]); c.line(10, 11, 10, 6, C["line"], 1.6); c.line(10, 11, 13, 13, C["line"], 1.6)
    c.rect(8, 2, 12, 4, C["grey"])


def music(c):
    c.line(7, 4, 7, 15, C["white"], 2); c.line(7, 4, 16, 2, C["white"], 2); c.line(16, 2, 16, 13, C["white"], 2)
    c.disc(5, 15.5, 2.8, C["white"]); c.disc(14, 13.5, 2.8, C["white"])


def admission(c):
    c.rect(2, 5, 18, 15, C["yellow"]); c.rect(7, 5, 8.5, 15, C["orange"])


def stats(c):
    graph(c)


def fence(c):
    for x in (3, 9, 15):
        c.rect(x, 4, x + 3, 17, C["brown"])
    c.rect(1, 7, 19, 9, C["sand"]); c.rect(1, 12, 19, 14, C["sand"])


def ribbon(c):
    star(c, "orange")


# ---- frames -----------------------------------------------------------------------------------------------
def tab_frame(active):
    """A 31x27 tab: raised bevel; the active tab has no bottom edge and a lighter face."""
    w, h = 31, 27
    cv = Canvas(w, h)
    face = C["white"] if active else C["grey"]
    for y in range(1, h if active else h - 1):
        for x in range(1, w - 1):
            cv.px[y][x] = face
    for x in range(1, w - 1):
        cv.px[0][x] = C["line"]
        if not active:
            cv.px[h - 1][x] = C["line"]
    for y in range(1, h - (0 if active else 1)):
        cv.px[y][0] = C["line"]; cv.px[y][w - 1] = C["line"]
    return crop(cv)


# ---- small art (M13 step 7): drawn straight on the canvas that `small()` outlines ---------------------------
def arrow_up(c):
    c.poly([(c.w / 2, 0), (c.w, c.h * 0.55), (c.w * 0.7, c.h * 0.55), (c.w * 0.7, c.h), (c.w * 0.3, c.h),
            (c.w * 0.3, c.h * 0.55), (0, c.h * 0.55)], C["green"])


def arrow_down(c):
    c.poly([(c.w / 2, c.h), (c.w, c.h * 0.45), (c.w * 0.7, c.h * 0.45), (c.w * 0.7, 0), (c.w * 0.3, 0),
            (c.w * 0.3, c.h * 0.45), (0, c.h * 0.45)], C["red"])


def arrow_right(c):
    c.poly([(c.w, c.h / 2), (c.w * 0.45, 0), (c.w * 0.45, c.h * 0.3), (0, c.h * 0.3), (0, c.h * 0.7),
            (c.w * 0.45, c.h * 0.7), (c.w * 0.45, c.h)], C["dgrey"])


def _face(c, colour, smile):
    """An 11 x 11 face: two eyes and a one-pixel mouth, drawn pixel by pixel to stay crisp."""
    c.disc(c.w / 2, c.h / 2, c.w / 2, C[colour])
    for x, y in ((3, 3), (3, 4), (7, 3), (7, 4)):
        c.set(x, y, C["line"])
    mouth = ((2, 6), (3, 7), (4, 7), (5, 7), (6, 7), (7, 7), (8, 6)) if smile else (
        (2, 8), (3, 7), (4, 7), (5, 7), (6, 7), (7, 7), (8, 8))
    for x, y in mouth:
        c.set(x, y, C["line"])


def smile(c):
    _face(c, "green", True)


def frown(c):
    _face(c, "red", False)


def sun(c, scale=1.0):
    cx, cy = c.w * (0.5 if scale == 1.0 else 0.36), c.h * (0.5 if scale == 1.0 else 0.38)
    core = c.w * 0.2 * scale
    for i in range(8):
        a = i * math.pi / 4
        c.line(cx + math.cos(a) * core * 1.5, cy + math.sin(a) * core * 1.5,
               cx + math.cos(a) * core * 2.3, cy + math.sin(a) * core * 2.3, C["orange"], 1.8)
    c.disc(cx, cy, core * 1.2, C["yellow"])


def sun_cloud(c):
    sun(c, 0.75)
    c.disc(c.w * 0.45, c.h * 0.72, c.h * 0.17, C["white"])
    c.disc(c.w * 0.64, c.h * 0.66, c.h * 0.22, C["white"])
    c.disc(c.w * 0.82, c.h * 0.74, c.h * 0.15, C["white"])
    c.rect(c.w * 0.45, c.h * 0.74, c.w * 0.85, c.h * 0.9, C["white"])


def exit_door(c):
    """The title screen's exit button: a doorway and an arrow out of it, on a 18 x 18 grid for place_scaled."""
    c.rect(1, 1, 11, 18, C["brown"]); c.rect(3, 3, 9, 18, C["dblue"])
    c.disc(8, 11, 0.9, C["yellow"])
    c.poly([(18, 9.5), (13, 5), (13, 8), (9, 8), (9, 11), (13, 11), (13, 14)], C["red"])


def palette_swatch(width, height):
    """A colour button, in the primary remap range so the engine paints it in the colour it is drawn with."""
    cv = Canvas(width, height)
    cv.rect(0, 0, width, height, palette.PRIMARY_REMAP["mid"])
    cv.rect(1, 1, width - 1, 2, palette.PRIMARY_REMAP["light"]); cv.rect(1, 1, 2, height - 1, palette.PRIMARY_REMAP["light"])
    cv.rect(1, height - 2, width - 1, height - 1, palette.PRIMARY_REMAP["dark"])
    cv.rect(width - 2, 1, width - 1, height - 1, palette.PRIMARY_REMAP["dark"])
    for x in range(width):
        cv.set(x, 0, C["line"]); cv.set(x, height - 1, C["line"])
    for y in range(height):
        cv.set(0, y, C["line"]); cv.set(width - 1, y, C["line"])
    return crop(cv)


def ride_mask(size, corner=3):
    """The new-ride list's picture mask: every pixel but the rounded corners lets the ride's image through."""
    cv = Canvas(size, size)
    cv.rect(0, 0, size, size, C["white"])
    for i in range(corner):
        for j in range(corner - i):
            for x, y in ((i, j), (size - 1 - i, j), (i, size - 1 - j), (size - 1 - i, size - 1 - j)):
                cv.px[y][x] = None
    return crop(cv)
