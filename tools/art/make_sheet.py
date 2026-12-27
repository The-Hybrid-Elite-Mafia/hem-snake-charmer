"""Cuts and arranges Steven's own HEM art (read from The Hybrid Core's assets, never changed there) for this panel:
  assets/panel.jpg  the empty plate: his whole HEM-Board frame pixel for pixel (badge, light bars, screws, vents), with dark
                    gunmetal dividers and sunk windows over his circuit board; panel-standalone.jpg has room for AUDIO
  assets/sheet.png  the moving parts: knobs split into a fixed skirt and a turning cap, buttons, power button, LED columns
                    (his), crown and snake (tools/art/make_art.py)
No numbers, names or settings are in any picture. Usage: make_sheet.py <hybridcore/assets> <snake-art.png> <out folder>"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

src, art, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
W, H = 2576, 1449                    # design units: the shape of his picture, so the frame is never stretched
board = Image.open(src / 'faceplates/HEM-Board-4K.jpg').convert('RGB')
PW, PH = board.size                  # his picture is used pixel for pixel
P = PW / W                           # picture pixels per design unit
px = lambda u: int(round(u * P))
F = np.float32
img = np.asarray(board, F).copy()
yy, xx = np.mgrid[0:PH, 0:PW].astype(F); xx = (xx + .5) / P; yy = (yy + .5) / P

# ---- shapes in design units: distance to a plate with cut corners, like his frame
def plate_d(x, y, w, h, c):
    X, Y = np.abs(xx - x - w / 2), np.abs(yy - y - h / 2)
    return np.maximum(np.maximum(X - w / 2, Y - h / 2), (X + Y - (w / 2 + h / 2 - c)) * .7071)
def paint(rgb, alpha, d): global img; img = img * (1 - alpha[..., None]) + rgb * alpha[..., None]
def cover(d): return np.clip(.5 - d * P / 1.2, 0, 1)

# ---- dark gunmetal, brushed: fine horizontal grain, light from the top-left, a breath of cyan left and orange right
rng = np.random.default_rng(7)
def grain(n, blur):
    g = Image.fromarray((rng.random((PH, PW // 8)) * 255).astype(np.uint8)).resize((PW, PH), Image.BICUBIC).filter(ImageFilter.BoxBlur((blur, 0)))
    g = np.asarray(g, F); return (g - g.mean()) / g.std() * n
metal = 50 + grain(3.2, 60) + grain(2.0, 14) + 9 * np.cos((xx - 520) / 210) * np.cos(xx / 97 + 1)
metal = metal[..., None] * np.array([.95, 1.0, 1.07], F)
metal += np.clip(1 - xx / 700, 0, 1)[..., None] * np.array([-3, 5, 8], F) + np.clip((xx - 1876) / 700, 0, 1)[..., None] * np.array([10, 2, -6], F)
def lit_edge(d, width, sign):
    """Machined bevel: how much light its slope catches (+ towards the top-left)."""
    gy, gx = np.gradient(d, 1 / P)
    slope = (-.55 * gx - .80 * gy) * sign
    return slope * np.clip(1 - np.abs(d + width / 2) / (width / 2), 0, 1)
def gunmetal(d, bevel=7):
    drop = np.clip(1 - np.clip(np.roll(np.roll(d, px(5), 0), px(3), 1), 0, None) / 8, 0, 1) * .75      # its shadow on the board
    paint(np.zeros(3, F), drop * (d > 0) * (d < 8), d)
    e = lit_edge(d, bevel, 1)
    c = metal + np.clip(e, 0, 1)[..., None] * np.array([118, 124, 132], F) + np.clip(e, -1, 0)[..., None] * 34
    line = np.clip(1 - np.abs(d + bevel + .8) / .9, 0, 1); c = c * (1 - .55 * line[..., None])
    paint(c, cover(d), d)
def window(x, y, w, h, c=16, fill=None, rim=5.0):
    """A sunk glass window in a machined rim: lit at the bottom-right, dark at the top-left."""
    d = plate_d(x, y, w, h, c)
    e = lit_edge(d, rim, -1)
    r = metal * .55 + np.clip(e, 0, 1)[..., None] * np.array([120, 128, 138], F) + np.clip(e, -1, 0)[..., None] * 26 + 16
    paint(r, cover(d), d)
    i = d + rim
    f = (np.array([7, 9, 12], F) + 7 * np.clip(1 - (yy - y) / h, 0, 1)[..., None]**3) if fill is None else fill
    f = f * np.clip(.35 - np.clip(i, None, 0) / min(26, h * .25), .35, 1)[..., None]
    paint(f, cover(i), i)

DX, DY = 188, 118                    # where the 2200-wide panel sits inside his frame
clean = img.copy()
# the board is calm (darker, soft-edged) wherever live text will stand
QUIET = [(456, 820, 150, 36), (738, 820, 188, 36), (1276, 820, 80, 36), (1466, 820, 116, 36), (1690, 820, 84, 36), (376, 690, 190, 74), (680, 748, 860, 26)]
for ox in (44, 1864): QUIET += [(ox + 112, 268, 68, 496), (ox + 18, 782, 86, 84), (ox + 98, 184, 96, 34)]
QUIET += [(1305, 194, 530, 38)]                                     # the standalone's audio line, above the spectrum
q = Image.new('L', (PW, PH), 255)
for (x, y, w, h) in QUIET: q.paste(40, (px(x + DX), px(y + DY), px(x + DX + w), px(y + DY + h)))
q = np.asarray(q.filter(ImageFilter.GaussianBlur(px(7))), F)[..., None] / 255
under = lambda dark: (clean * q + np.array([5, 9, 11], F) * (1 - q)) * (1 - dark)

side = [(44 + DX, 290, 292, 968), (1864 + DX, 290, 292, 968)]
strip, deck, screen = (356 + DX, 784, 1488, 122), (356 + DX, 924, 1488, 334), (356 + DX, 384, 1488, 382)
# the gunmetal dividers: one piece around all the lower windows, cut away under the badge
G = 10
# the plugin's plate ends at MATCH; the standalone's is longer, for its AUDIO button, and has a calm spot for its audio line
for name, left, alone in (('panel.jpg', 1830, False), ('panel-standalone.jpg', 1634, True)):
    img = np.where((yy > 290)[..., None] & (yy < 372)[..., None] & (xx > 1460)[..., None], clean * q, clean) if alone else clean.copy()
    body = np.minimum(np.minimum(plate_d(side[0][0] - G, 290 - G, 292 + 2 * G, 968 + 2 * G, 24), plate_d(side[1][0] - G, 290 - G, 292 + 2 * G, 968 + 2 * G, 24)),
                      plate_d(300 + DX, 384 - G, 1600, 874 + 2 * G, 0))
    gunmetal(body)
    for r in side: window(*r, 18, under(.12))
    window(*deck, 18, under(.12)); window(*strip, 14, under(.45)); window(*screen, 18)
    # header: two gunmetal plates, with the badge free between them
    for r in ((226, 172, 716, 103), (left, 172, 2350 - left, 103)): gunmetal(plate_d(*r, 22), 6)
    window(240, 181, 688, 85, 16)
    window(1636 + DX, 686 + DY, 186, 82, 12, None, 3.5)
    for cx in (190, 528, 832, 1316, 1524, 1732, 2010): window(cx - 88 + DX, 1078 + DY, 176, 50, 9, None, 3)
    for x in (148, 1968):
        for y in (780, 826): window(x + DX, y + DY, 170, 42, 8, None, 3)
    plate = Image.fromarray((img + .5).clip(0, 255).astype(np.uint8))
    # the badge, the light bars and the frame must be his, untouched
    KEEP = dict(badge=(1655, 0, 2170, 550), top_cyan=(640, 170, 1640, 240), top_orange=(2210, 170, 3210, 240), left=(0, 0, 240, 2160), right=(3600, 0, 3840, 2160),
                bottom=(0, 1912, 3840, 2160), top=(0, 0, 3840, 240))
    for part_name, b in KEEP.items(): assert np.array_equal(np.asarray(plate.crop(b)), np.asarray(board.crop(b))), part_name + ' is covered'
    plate.save(out / name, quality=95, subsampling=0, optimize=True)

# ================================================ parts =================================================
part = lambda n: Image.open(src / 'parts' / (n + '.png')).convert('RGBA')
sheet = Image.open(art).convert('RGBA')
sheet = sheet.crop((0, 0, 2048, 1024))
def put(img, x, y): sheet.paste(img, (x, y))
def knob(name):
    a = np.asarray(part(name), np.float32).copy(); h, w = a.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); cx, cy = 127.5, 127.5
    r = np.hypot(xx - cx, yy - cy) / 128; ang = np.arctan2(xx - cx, cy - yy)
    base = a.copy()
    # the pointer crosses the skirt at the top: take that wedge from just beside it
    wedge = (np.abs(ang) < .20) & (r > .60)
    na = np.where(ang >= 0, .40 - ang, -.40 - ang); sx = np.clip((cx + np.sin(na) * r * 128).round().astype(int), 0, w - 1); sy = np.clip((cy - np.cos(na) * r * 128).round().astype(int), 0, h - 1)
    base[wedge] = a[sy[wedge], sx[wedge]]
    # the light ring goes dark: its groove keeps the art's own darkest tone at each radius
    ring = np.clip((r - .725) / .02, 0, 1) * np.clip((.90 - r) / .02, 0, 1)
    k = (r * 128).astype(int); low = np.zeros((200, 3), np.float32)
    for q in range(200):
        v = a[k == q][:, :3]
        if len(v): g = np.percentile(v.mean(1), 22); low[q] = (g * .92, g * .97, g * 1.03)
    groove = low[np.minimum(k, 199)] * (1 + .25 * np.cos(ang + .7))[..., None]
    base[..., :3] = base[..., :3] * (1 - ring[..., None]) + groove * ring[..., None]
    # the cap with its pointer
    cap = a.copy(); alpha = np.clip((.668 - r) * 128 + .5, 0, 1)
    pointer = np.clip(5.2 - np.abs(xx - cx), 0, 1) * (yy < cy) * np.clip((.74 - r) * 128 + .5, 0, 1)
    cap[..., 3] = 255 * np.maximum(alpha, pointer)
    f = lambda z: Image.fromarray(z.clip(0, 255).astype(np.uint8), 'RGBA')
    return f(base), f(cap)
def swapped(img): r, g, b, a = img.split(); return Image.merge('RGBA', (b, g, r, a))   # amber light -> cyan light, cyan -> amber
def clear(img, colour):   # a lit face is even and bright, so the name on it is easy to read; its rim stays as he made it
    yy, xx = np.mgrid[0:128, 0:128].astype(np.float32)
    v = np.clip(1.06 - .20 * (yy - 26) / 76, 0, 1.1)[..., None] * np.array(colour, np.float32)
    f = Image.fromarray(np.dstack([v.clip(0, 255), np.full((128, 128), 255)]).astype(np.uint8), 'RGBA')
    m = Image.new('L', (128, 128), 0); m.paste(235, (33, 33, 95, 95)); return Image.composite(f, img, m.filter(ImageFilter.GaussianBlur(2)))
def amber(img):   # only the light in the middle changes colour, the metal frame stays his
    r, g, b, a = swapped(img).split(); lit = Image.merge('RGBA', (r, g.point(lambda v: int(v * .74)), b, a))
    m = Image.new('L', img.size, 0); m.paste(255, (24, 24, 104, 104)); return Image.composite(lit, part('square-off'), m.filter(ImageFilter.GaussianBlur(3)))
x = 540
for n in ('knob-cyan', 'knob-amber'):
    b, c = knob(n); put(b, x, 8); put(c, x + 264, 8); x += 528
x = 540
for i in (part('power-on'), part('power-off')): put(i, x, 272); x += 200
for i in (clear(part('square-on'), (70, 228, 255)), part('square-off'), clear(amber(part('square-on')), (255, 178, 52))): put(i, x, 272); x += 136
on, off = part('led-column-on'), part('led-column-off')
for i in (off, on, swapped(on)): put(i, x, 272); x += 104
sheet.save(out / 'sheet.png', optimize=True)
if len(sys.argv) > 4:
    bg = Image.new('RGB', sheet.size, (60, 66, 74)); bg.paste(sheet, (0, 0), sheet); bg.save(sys.argv[4] + '/sheet_view.png')

# ---- the program icon: his square button with the crown on it
c = sheet.crop((48, 60, 484, 472)); b = part('square-off').resize((1024, 1024), Image.LANCZOS)
c = c.resize((640, int(640 * c.height / c.width)), Image.LANCZOS); b.alpha_composite(c, (192, 205))
b.resize((256, 256), Image.LANCZOS).save(out.parent / 'app/resources/SnakeCharmer.ico', sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
