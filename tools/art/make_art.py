"""Renders this project's own metal art: the crown and the snake (dark and lit) -> assets/snake-art.png.
Real 3D: shapes are described as solids, traced by ray marching and lit by one studio (light from the top-left,
cyan from the left, amber from the right) so they sit with the metal in Steven's parts sheet.
No numbers or settings are in the pictures. Needs numpy and Pillow. Usage: make_art.py out.png [preview]"""
import sys
import numpy as np
from PIL import Image

F = np.float32
def L(*c): return np.sqrt(sum(x * x for x in c))
def smin(a, b, k): h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h)
def smax(a, b, k): return -smin(-a, -b, k)
def ellipsoid(x, y, z, cx, cy, cz, rx, ry, rz):
    x, y, z = x - cx, y - cy, z - cz
    k0 = L(x / rx, y / ry, z / rz); k1 = L(x / rx**2, y / ry**2, z / rz**2)
    return k0 * (k0 - 1) / np.maximum(k1, 1e-6)

def march(sdf, x, y, z0, z1, steps=110, relax=0.7):
    z = np.full_like(x, z0); alive = np.ones(x.shape, bool); hit = np.zeros(x.shape, bool)
    for _ in range(steps):
        d = sdf(x, y, z)[0]
        hit |= alive & (d < 0.0012); alive &= ~hit & (z > z1)
        z = np.where(alive, z - np.maximum(d * relax, 0.0008), z)
    e = 0.0016
    f = lambda a, b, c: sdf(a, b, c)[0]
    n = np.stack([f(x + e, y, z) - f(x - e, y, z), f(x, y + e, z) - f(x, y - e, z), f(x, y, z + e) - f(x, y, z - e)])
    n /= np.maximum(L(*n), 1e-9)
    ao = np.ones_like(x)
    for i, w in ((1, 1.5), (2, 1.1), (4, .7)):
        h = 0.02 * i; ao -= w * np.clip(h - f(x + n[0] * h, y + n[1] * h, z + n[2] * h), 0, 1) * 6
    return hit, z, n, np.clip(ao, 0.12, 1), sdf(x, y, z)[1]

def box(v, a, b, s): return 1 / (1 + np.exp(-(v - a) / s)) - 1 / (1 + np.exp(-(v - b) / s))
def studio(n):
    """What polished metal sees: (grey light, cyan, amber)."""
    rx, ry, rz = 2 * n[2] * n[0], 2 * n[2] * n[1], 2 * n[2] * n[2] - 1
    g = 0.10 + 0.20 * np.clip(ry, 0, 1) + 0.9 * box(ry, .28, .62, .05) * (0.45 + .55 * box(rx, -.95, .25, .12))
    g += 0.32 * box(ry, -.55, -.30, .05) + 0.10 * np.clip(rz, 0, 1)
    g += 1.6 * np.exp(-((rx + .38)**2 + (ry - .50)**2 + (rz - .77)**2) / .025)
    g += 0.45 * np.clip(-.48 * n[0] + .62 * n[1] + .62 * n[2], 0, 1)**2
    return g, np.clip(-rx - .35, 0, 1)**1.2 * 1.6 * (rz < .75), np.clip(rx - .35, 0, 1)**1.2 * 1.6 * (rz < .75)

def tone(c): c = np.clip(c, 0, None); c = c * np.clip(c / .42, .25, 1.0)**.35; c = c * (1 + c / 5) / (1 + c * .72); return np.where(c < .0031308, 12.92 * c, 1.055 * np.clip(c, 1e-8, None)**(1 / 2.4) - .055)
def finish(rgb, alpha, ss):
    h, w = alpha.shape[0] // ss, alpha.shape[1] // ss
    a = alpha[:h * ss, :w * ss].reshape(h, ss, w, ss).mean((1, 3))
    c = (rgb * alpha)[:, :h * ss, :w * ss].reshape(3, h, ss, w, ss).mean((2, 4)) / np.maximum(a, 1e-4)
    out = np.dstack([np.clip(tone(c), 0, 1).transpose(1, 2, 0), a])
    return Image.fromarray((out * 255 + .5).astype(np.uint8), 'RGBA')
def grid(w, h, ss, x0, y0, u):
    y, x = np.mgrid[0:h * ss, 0:w * ss].astype(F)
    return x0 + (x + .5) / ss * u, y0 - (y + .5) / ss * u

# ---- crown -------------------------------------------------------------------------------------------------
def crown(w, h, ss):
    x, y = grid(w, h, ss, -1.12, 1.12, 2.24 / w)
    tilt = .13; ct, st = np.cos(tilt), np.sin(tilt)
    pts = 8
    def sdf(px, py, pz):
        # looked at from a little above
        Y = py * ct + pz * st; Z = -py * st + pz * ct; X = px
        flare = .70 + .20 * np.clip((Y + .62) / 1.2, 0, 1.2)
        rad = L(X, Z); a = np.arctan2(X, Z)
        seg = 2 * np.pi / pts; k = np.round(a / seg); da = (a - k * seg)
        tall = np.where(k % 2 == 0, 1.0, .74)
        top = -.42 + tall * 1.02 * (1 - np.clip(np.abs(da) / (seg * .5), 0, 1))**1.0
        shell = np.abs(rad - flare) - .045
        wall = smax(shell, smax((Y - top) * .42, -.62 - Y, .02), .04) - .012
        base1 = L(np.maximum(np.abs(rad - .735) - .03, 0), np.maximum(np.abs(Y + .60) - .055, 0)) - .035
        base2 = L(np.maximum(np.abs(rad - .765) - .015, 0), np.maximum(np.abs(Y + .29) - .012, 0)) - .030
        gold = np.minimum(smin(wall, base1, .03), base2)
        r2 = .70 + .20 * np.clip((-.42 + tall * 1.02 + .62) / 1.2, 0, 1.2)
        cx, cz = r2 * np.sin(k * seg), r2 * np.cos(k * seg)
        orb = L(X - cx, Y - (-.42 + tall * 1.02 - .02), Z - cz) - np.where(k % 2 == 0, .085, .066)
        gx, gz = .80 * np.sin(k * seg), .80 * np.cos(k * seg)
        gem = L((X - gx), (Y + .445) * .95, (Z - gz)) - np.where(k % 2 == 0, .082, .052)
        gem = np.where(True, gem, gem)
        d = np.minimum(np.minimum(gold, orb), gem)
        m = np.where(gem < np.minimum(gold, orb) + .002, np.where(k % 2 == 0, 1, 2), 0)
        return d, m
    hit, z, n, ao, m = march(sdf, x, y, 1.3, -1.3)
    g, cy, am = studio(n)
    gold = np.array([1.0, .50, .055], F)[:, None, None] * g**1.2 * 2.1 + np.array([1, .86, .55], F)[:, None, None] * np.clip(g - 1.1, 0, 2) * .8
    gold += np.array([.02, .55, .75], F)[:, None, None] * cy * .22 + np.array([1, .35, .03], F)[:, None, None] * am * .5
    spec = np.clip(g - .55, 0, 2)
    ruby = np.array([.75, .015, .03], F)[:, None, None] * (.25 + g) + spec * .75
    cyan = np.array([.01, .55, .80], F)[:, None, None] * (.35 + g) + spec * .75
    gold = gold * np.where(z < 0, .30, 1)          # the far side stays in shade, so the front reads clearly
    c = np.where(m == 0, gold, np.where(m == 1, ruby, cyan)) * ao
    return finish(c, hit.astype(F), ss)

# ---- the snake: units are the panel's design units, head at the left ------------------------------------------
U = 1.9                                   # picture pixels per design unit
X0, X1, HALF = -132.0, 928.0, 46.0        # picture edges around the start of the body (x = 0) and its middle line
BODY, SCALES, H0, TIP = 910.0, 40, 25.0, 0.62
def snake(lit, ss):
    w, h = int((X1 - X0) * U), int(2 * HALF * U)
    x, y = grid(w, h, ss, X0, HALF, 1 / U)
    # -- scales: overlapping armour plates on a round body, each a raised chevron with a ridge
    sw = BODY / SCALES
    half = H0 * (1 - .62 * np.clip(x / BODY, 0, 1.02))
    v = np.clip(y / np.maximum(half, 1), -1, 1)
    s = (x - sw * TIP * (1 - np.abs(v))) / sw; i = np.floor(s); t = s - i
    inside = (np.abs(y) < half) & (i >= 0) & (i < SCALES)
    edge = np.minimum(np.minimum(t - .09, .91 - t) * sw * .85, (half - np.abs(y)) * .9)
    plate = inside & (edge > 0)
    def height(xx, yy):
        hh = H0 * (1 - .62 * np.clip(xx / BODY, 0, 1.02)); vv = np.clip(yy / np.maximum(hh, 1), -1, 1)
        q = (xx - sw * TIP * (1 - np.abs(vv))) / sw; tt = q - np.floor(q)
        e = np.minimum(np.minimum(tt - .09, .91 - tt) * sw * .85, (hh - np.abs(yy)) * .9)
        bev = 3.4 * (1 - (1 - np.clip(e / 3.6, 0, 1))**2)
        return hh * .62 * np.sqrt(np.clip(1 - (vv * .97)**2, 0, 1)) + bev + 2.2 * np.clip(1 - np.abs(yy) / 3.2, 0, 1) - 2.6 * tt
    e = .25
    nx = -(height(x + e, y) - height(x - e, y)) / (2 * e); ny = -(height(x, y + e) - height(x, y - e)) / (2 * e)
    n = np.stack([nx, ny, np.ones_like(nx)]); n /= L(*n)
    g, cy, am = studio(n)
    steel = lambda g, cy, am, k: np.array([.80, .86, .95], F)[:, None, None] * g * k + np.array([.02, .55, .75], F)[:, None, None] * cy * .35 + np.array([1, .36, .04], F)[:, None, None] * am * .35
    gap = np.array([.004, .005, .006], F)[:, None, None] * np.ones_like(g)
    if lit:
        core = np.clip(edge / 6, 0, 1)**.6
        c = np.array([1.0, .27, .008], F)[:, None, None] * (.30 + 1.05 * core) + np.array([1, .62, .10], F)[:, None, None] * core**3 * .55 * np.exp(-(v / .55)**2)
        c = c * (.55 + .55 * g) + np.array([1, .8, .5], F)[:, None, None] * np.clip(g - .9, 0, 2) * .4
        spill = np.array([.35, .07, .002], F)[:, None, None] * np.ones_like(g)
        col = np.where(plate, c, spill)
    else:
        rub = .75 + .25 * np.sin(y * 9 + np.sin(x * .7) * .4)
        col = np.where(plate, steel(g, cy, am, .34) * rub * (.6 + .4 * np.clip(edge / 3, 0, 1)), gap)
    alpha = inside.astype(F)
    # -- head: solid, traced
    m = x < 30
    k = 1 / 46.0
    hx, hy = x[:, m[0]] * k, y[:, m[0]] * k
    def sdf(px, py, pz):
        ay = np.abs(py)
        skull = ellipsoid(px, ay, pz, -.78, 0, .02, .74, .54, .40)
        jaw = ellipsoid(px, ay, pz, -.52, .34, -.05, .44, .34, .26)
        snout = ellipsoid(px, ay, pz, -1.36, 0, -.02, .62, .30, .26)
        neck = ellipsoid(px, ay, pz, .02, 0, -.05, .55, .56, .36)
        d = smin(smin(smin(skull, jaw, .16), snout, .22), neck, .14)
        brow = ellipsoid(px, ay * .93 + px * .30, pz, -1.02, 0, .27, .30, .06, .11)
        d = smin(d, brow, .05)
        ridge = ellipsoid(px, ay, pz, -.72, 0, .36, .62, .035, .10); d = smin(d, ridge, .05)
        # armour seams
        for a, b in ((-.42, .55), (-.14, .55)):
            d = smax(d, -(np.abs(px - a + ay * b) - .010), .025) if a < 0 else d
        nostril = L(px + 1.84, ay - .11, (pz - .13)) - .035; d = smax(d, -nostril, .02)
        socket = ellipsoid(px, ay, pz, -1.10, .285, .23, .17, .095, .12); d = smax(d, -socket, .03)
        eye = ellipsoid(px, ay, pz, -1.10, .275, .185, .135, .072, .085)
        return np.minimum(d, eye), (eye < d + .001).astype(F)
    hit, z, n, ao, eye = march(sdf, hx, hy, .9, -.2, 90)
    g, cy, am = studio(n)
    head = steel(g, cy, am, .62) * ao
    slit = np.exp(-(((hx + 1.10) + 0) / .022)**2)
    glow = np.array([1, .30, .01], F)[:, None, None] * 1.5 if lit else np.array([.10, .035, .006], F)[:, None, None]
    ec = glow * (1 - .92 * slit) + np.clip(g - 1, 0, 1) * .3
    head = np.where(eye > 0, ec, head)
    sub = m[0]
    C = col[:, :, sub]; A = alpha[:, sub]
    # tongue
    tx, ty = x[:, sub], np.abs(y[:, sub])
    cen = np.clip((-106 - tx) * .45, 0, 9)
    tongue = (tx < -80) & (tx > -127) & (np.abs(ty - cen) < 1.7)
    tc = np.array([.55, .10, .01], F)[:, None, None] * (1.6 if lit else .35) * np.ones_like(tx)
    C = np.where(tongue, tc, C); A = np.where(tongue, 1, A)
    sh = np.clip(1 - np.clip(x[:, sub] - 14, 0, 14) / 14, 0, 1)
    C = C * (1 - .75 * sh)
    col[:, :, sub] = np.where(hit, head, C); alpha[:, sub] = np.where(hit, 1, A)
    return finish(col, alpha, ss)

if __name__ == '__main__':
    ss = 3
    sheet = Image.new('RGBA', (2048, 1024), (0, 0, 0, 0))
    sheet.paste(crown(512, 512, ss), (8, 8))
    sheet.paste(snake(False, ss), (8, 536))
    sheet.paste(snake(True, ss), (8, 726))
    sheet.save(sys.argv[1], optimize=True)
    if len(sys.argv) > 2:
        bg = Image.new('RGB', sheet.size, (28, 32, 38)); bg.paste(sheet, (0, 0), sheet); bg.save(sys.argv[2])
