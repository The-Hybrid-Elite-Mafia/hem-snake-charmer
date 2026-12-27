"""Cuts and arranges Steven's own HEM art (read from The Hybrid Core's assets, never changed there) for this panel:
  assets/panel.jpg  the empty plate: his Main-Faceplate frame, chrome and glass, his circuit board under dark glass
  assets/sheet.png  the moving parts: knobs split into a fixed skirt and a turning cap, buttons, power button, LED columns
                    (his), crown and snake (tools/art/make_art.py)
No numbers, names or settings are in either picture. Usage: make_sheet.py <hybridcore/assets> <snake-art.png> <out folder>"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

src, art, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
P = 1.5                              # picture pixels per design unit
W, H = 2200, 1180
face = Image.open(src / 'faceplates/Main-Faceplate.png').convert('RGB')
board = Image.open(src / 'faceplates/HEM-Board-4K.jpg').convert('RGB')
K = W * P / 3840                     # faceplate pixel -> picture pixel
px = lambda u: int(round(u * P))

def piece(box, size): return face.crop(tuple(int(v) for v in box)).resize((max(1, int(size[0])), max(1, int(size[1]))), Image.LANCZOS)

plate = Image.new('RGB', (px(W), px(H)))
PW, PH = plate.size
# ---- header bar: top edge, stretched brushed middle, seam with the blue light
top, mid, seam = 60, 178, 226
y1, y3 = round(top * K), px(152); y2 = y3 - round((seam - mid) * K)
f2 = face.copy()
sock = face.crop((250, 0, 420, 226)).transpose(Image.FLIP_LEFT_RIGHT); 
sm = Image.new('L', (170, 156), 0); sm.paste(255, (12, 0, 150, 156)); sm = sm.filter(ImageFilter.GaussianBlur(5)); f2.paste(sock.crop((0, 40, 170, 196)), (78, 40), sm)   # no empty socket in the bar
def slab(img, a, b, ya, yb): plate.paste(img.crop((0, a, 3840, b)).resize((PW, yb - ya), Image.LANCZOS), (0, ya))
slab(f2, 0, top, 0, y1); slab(f2, top, mid, y1, y2); slab(f2, mid, seam, y2, y3)
# ---- body: his bottom bar grown to the full height (the brushed middle repeats mirrored), his lit edges left and right
b0, b1, b2, b3 = 1962, 2010, 2070, 2160
yb1 = y3 + round((b1 - b0) * K); yb2 = PH - round((b3 - b2) * K)
slab(face, b2, b3, yb2, PH)
band = face.crop((0, b1, 3840, b2)).resize((PW, round((b2 - b1) * K)), Image.LANCZOS)
flip = band.transpose(Image.FLIP_TOP_BOTTOM); y, n = yb1, 0
while y < yb2: 
    t = band if n % 2 == 0 else flip; plate.paste(t.crop((0, 0, PW, min(t.height, yb2 - y))), (0, y)); y += t.height; n += 1
slab(face, b0, b1, y3, yb1)
edge = 62
for x0, dx in ((0, 0), (3840 - edge, PW - round(edge * K))):
    plate.paste(piece((x0, 226, x0 + edge, 2070), (round(edge * K), yb2 - y3)), (dx, y3))
# ---- windows: his glass display with its chrome bezel, cut in nine
gx, gy, gw, gh, gc = 2627, 235, 1126, 218, 62
def window(x, y, w, h, scale, fill=None, dark=0.0):
    X, Y, Wd, Hd, c = px(x), px(y), px(w), px(h), max(2, round(gc * K * scale))
    xs, ys = (0, c, Wd - c, Wd), (0, c, Hd - c, Hd)
    sx, sy = (gx, gx + gc, gx + gw - gc, gx + gw), (gy, gy + gc, gy + gh - gc, gy + gh)
    tile = Image.new('RGB', (Wd, Hd))
    for j in range(3):
        for i in range(3): tile.paste(piece((sx[i], sy[j], sx[i + 1], sy[j + 1]), (xs[i + 1] - xs[i], ys[j + 1] - ys[j])), (xs[i], ys[j]))
    m = round(31 * K * scale); yy, xx = np.mgrid[0:Hd, 0:Wd].astype(np.float32)
    def rounded(inset, r, soft):
        qx = np.abs(xx - Wd / 2 + .5) - (Wd / 2 - inset - r); qy = np.abs(yy - Hd / 2 + .5) - (Hd / 2 - inset - r)
        d = np.hypot(np.clip(qx, 0, None), np.clip(qy, 0, None)) + np.minimum(np.maximum(qx, qy), 0) - r
        return np.clip(.5 - d / soft, 0, 1)
    r = max(2, 24 * K * scale)
    inside = rounded(m, r, 1.5)
    a = np.asarray(tile, np.float32)
    if fill is None: f = np.zeros_like(a) + np.array([7, 9, 12], np.float32); f += (1 - yy / Hd)[..., None]**3 * 9
    else: f = np.asarray(fill, np.float32) * (1 - dark)
    shade = np.clip(rounded(m, r, 34 * scale * 2) * 1.6 - .55, .25, 1)[..., None]          # the edge throws a shadow into the well
    f = f * shade
    res = a * (1 - inside[..., None]) + f * inside[..., None]
    old = np.asarray(plate.crop((X, Y, X + Wd, Y + Hd)), np.float32)
    o = rounded(1, 47 * K * scale, 1.5)[..., None]
    plate.paste(Image.fromarray((old * (1 - o) + res * o + .5).clip(0, 255).astype(np.uint8)), (X, Y))
# the board is calm (darker, soft-edged) wherever live text will stand
QUIET = [(456, 820, 150, 36), (738, 820, 188, 36), (1276, 820, 80, 36), (1466, 820, 116, 36), (1690, 820, 84, 36), (376, 690, 190, 74), (680, 748, 860, 26)]
for ox in (44, 1864): QUIET += [(ox + 112, 268, 68, 496), (ox + 18, 782, 86, 84), (ox + 98, 184, 96, 34)]
# his circuit board, one continuous piece behind the lower windows
bd = board.crop((560, 690, 560 + int(1170 * 2112 / 968), 1860)).resize((px(2112), px(968)), Image.LANCZOS)
q = Image.new('L', bd.size, 255)
for (x, y, w, h) in QUIET: q.paste(40, (px(x - 44), px(y - 172), px(x - 44 + w), px(y - 172 + h)))
q = np.asarray(q.filter(ImageFilter.GaussianBlur(px(7))), np.float32)[..., None] / 255
bd = Image.fromarray((np.asarray(bd, np.float32) * q + np.array([5, 9, 11]) * (1 - q)).astype(np.uint8))
under = lambda x, y, w, h: bd.crop((px(x - 44), px(y - 172), px(x - 44) + px(w), px(y - 172) + px(h)))
DARK = .30
for r in ((44, 172, 292, 968), (1864, 172, 292, 968), (356, 806, 1488, 334), (356, 666, 1488, 122)): window(*r, .80, under(*r), DARK if r[3] != 122 else .60)
window(356, 172, 1488, 476, .80)
window(60, 31, 650, 102, .72)                                                                  # name plate
window(1636, 686, 186, 82, .50)                                                                # reduction number
for cx in (190, 528, 832, 1316, 1524, 1732, 2010): window(cx - 88, 1078, 176, 50, .42)
for x in (148, 1968):
    for y in (780, 826): window(x, y, 170, 42, .36)
plate = plate.filter(ImageFilter.UnsharpMask(.8, 40, 2))
plate.save(out / 'panel.jpg', quality=94, subsampling=0, optimize=True)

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
def amber(img):   # only the light in the middle changes colour, the metal frame stays his
    r, g, b, a = swapped(img).split(); lit = Image.merge('RGBA', (r, g.point(lambda v: int(v * .74)), b, a))
    m = Image.new('L', img.size, 0); m.paste(255, (24, 24, 104, 104)); return Image.composite(lit, part('square-off'), m.filter(ImageFilter.GaussianBlur(3)))
x = 540
for n in ('knob-cyan', 'knob-amber'):
    b, c = knob(n); put(b, x, 8); put(c, x + 264, 8); x += 528
x = 540
for i in (part('power-on'), part('power-off')): put(i, x, 272); x += 200
for i in (part('square-on'), part('square-off'), amber(part('square-on'))): put(i, x, 272); x += 136
on, off = part('led-column-on'), part('led-column-off')
for i in (off, on, swapped(on)): put(i, x, 272); x += 104
sheet.save(out / 'sheet.png', optimize=True)
if len(sys.argv) > 4:
    bg = Image.new('RGB', sheet.size, (60, 66, 74)); bg.paste(sheet, (0, 0), sheet); bg.save(sys.argv[4] + '/sheet_view.png')

# ---- the program icon: his square button with the crown on it
c = sheet.crop((48, 60, 484, 472)); b = part('square-off').resize((1024, 1024), Image.LANCZOS)
c = c.resize((640, int(640 * c.height / c.width)), Image.LANCZOS); b.alpha_composite(c, (192, 205))
b.resize((256, 256), Image.LANCZOS).save(out.parent / 'app/resources/SnakeCharmer.ico', sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
