#!/usr/bin/env python3
"""The game's face in the 3DS menu: icon.png (48x48) and a solid logo (banner.cgfx), made from build_data.
  menu_art.py <build_data> <flat.cgfx> <out dir>
  menu_art.py <build_data> - <out dir>              only icon.png and a flat banner.png, which need no model
flat.cgfx is the model bannertool makes for any 256x128 picture (unpack.py takes it out of a .bnr).  Its plain structure is
kept - one mesh, one bone, no animation - because the menu freezes on many others.  Only these things change: the mesh and the
picture, depth writing, cut-out transparency, and the bone's "always face the viewer", which is what keeps flat banners still:
the 3DS menu itself turns every model that does not have it."""
import sys, struct
from PIL import Image, ImageDraw

D, FLAT, OUT = sys.argv[1:4]
png = lambda n: Image.open('%s/gfx/%s.png' % (D, n)).convert('RGBA')

# ---------------------------------------------------------------- icon: Jill
def icon():
    idx = [l.split() for l in open(D + '/romfs/index.txt', encoding='utf-8')]
    spr = {(t[1], int(t[2])): tuple(map(int, t[5:9])) for t in idx if t and t[0] == 'spr'}
    c = next(t for t in idx if t[:2] == ['chr', 'sprite_jill'])[2:]
    f = next(t for t in idx if t[:3] == ['face', 'sprite_jill', 'smile'])[3:]
    pick = lambda a, b: b if a == '-' else a
    im = Image.new('RGBA', (300, 260))
    for name, dx, dy in ((pick(f[0], c[1]), 0, 0), (f[1], 0, 0), (pick(f[3], c[5]), int(c[6]), int(c[7])), (pick(f[2], c[2]), int(c[3]), int(c[4]))):
        if (name, 0) in spr:
            ox, oy, w, h = spr[(name, 0)]; im.alpha_composite(png(name + '_0'), (150 + ox + dx, 235 + oy + dy))
    x, y, w, h = im.getbbox(); box = (x - 2, y + 4, x - 2 + 104, y + 4 + 104)
    bg = Image.new('RGBA', (104, 104))
    for j in range(104):
        for i in range(104):
            k = j / 103; bg.putpixel((i, j), (int(255 - 120 * k), int(40 + 10 * k), int(120 + 40 * k), 255))
    bg.alpha_composite(im.crop(box)); ic = bg.convert('RGB').resize((48, 48), Image.LANCZOS)
    ImageDraw.Draw(ic).rectangle((0, 0, 47, 47), outline=(20, 8, 32)); ic.save(OUT + '/icon.png')

# ---------------------------------------------------------------- the solid logo
logo = png('intrologo2_0'); LW, LH = logo.size; SPLIT = 10              # rows above SPLIT are the small line of text
SW = [(28, 12, 46), (255, 40, 110), (150, 14, 66), (24, 118, 158), (12, 62, 92), (18, 8, 32), (90, 10, 44), (52, 170, 205)]
PLATE, NEON, NEON_D, CYAN, CYAN_D, EDGE, NEON_DD, CYAN_L = range(8)
tex = Image.new('RGBA', (256, 256))
hard = logo.copy(); hard.putalpha(logo.getchannel('A').point(lambda a: 255 if a > 110 else 0))
hard = Image.merge("RGBA", [c.point(lambda v: min(255, int(v * 1.35 + 6))) for c in hard.split()[:3]] + [hard.getchannel("A")])   # the 3DS screen is dark
big = hard.resize((LW * 2, LH * 2), Image.NEAREST); H2 = LH * 2; HALF = LW                    # two halves, one above the other
tex.paste(big.crop((0, 0, HALF + 2, H2)), (0, 0)); tex.paste(big.crop((HALF - 2, 0, LW * 2, H2)), (0, H2))
for i, c in enumerate(SW): tex.paste(c + (255,), (i * 24, 236, i * 24 + 24, 256))
K = 29.0 / (LW + 22); CY = -1.0                                         # units for a pixel; the menu's middle is a little below 0
V, I = [], []
def quad(p, uv):                                                        # corners counter-clockwise as seen from outside
    n = len(V); V.extend(a + b for a, b in zip(p, uv)); I.extend((n, n + 1, n + 2, n, n + 2, n + 3))
def flat(p, s): quad(p, [((s * 24 + 12) / 256, 1 - 246 / 256)] * 4)
def poly(p, s):
    n = len(V); V.extend(a + ((s * 24 + 12) / 256, 1 - 246 / 256) for a in p); I.extend(k for i in range(1, len(p) - 1) for k in (n, n + i, n + i + 1))
X = lambda px: (px - LW / 2) * K
Y = lambda py: (LH / 2 - py) * K + CY
turn = lambda p: [(-x, y, -z) for x, y, z in p]                         # the same thing on the back: half a turn, so it reads right there too

def octagon(m, cut):
    a, b, c, d = X(-m), X(LW + m), Y(LH + m), Y(-m); k = cut * K
    return [(a + k, c), (b - k, c), (b, c + k), (b, d - k), (b - k, d), (a + k, d), (a, d - k), (a, c + k)]
outer, inner = octagon(11, 10), octagon(8.6, 9)
ZP, ZR, ZL = 0.55, 0.95, 1.4                                            # half the plate, the frame, the letters
runs = []
for half in (0, 1):
    T = turn if half else (lambda p: p)
    poly(T([(x, y, ZP) for x, y in inner]), PLATE)
    for i in range(8):
        a, b, c, d = outer[i], outer[(i + 1) % 8], inner[i], inner[(i + 1) % 8]
        flat(T([a + (ZR,), b + (ZR,), d + (ZR,), c + (ZR,)]), NEON)                  # the frame's face
        flat(T([d + (ZP,), c + (ZP,), c + (ZR,), d + (ZR,)]), NEON_DD)               # its inside
        flat(T([a + (0.0,), b + (0.0,), b + (ZR,), a + (ZR,)]), NEON_D)              # its outside, to the middle
    def cap(x0, x1, y0, y1, z):                                                      # part of the picture, in logo pixels
        for h in (0, 1):
            a, b = max(x0, h * HALF / 2), min(x1, HALF / 2 if h == 0 else LW)
            u = lambda x: (x * 2 - (h * (HALF - 2))) / 256
            v = lambda y: 1 - (y * 2 + h * H2) / 256
            quad(T([(X(a), Y(y1), z), (X(b), Y(y1), z), (X(b), Y(y0), z), (X(a), Y(y0), z)]), [(u(a), v(y1)), (u(b), v(y1)), (u(b), v(y0)), (u(a), v(y0))])
    cap(0, LW, 0, SPLIT, ZP + 0.2); cap(0, LW, SPLIT, LH, ZL)
    A = hard.getchannel('A').load(); on = lambda x, y: SPLIT <= y < LH and 0 <= x < LW and A[x, y] > 0
    for y in range(SPLIT, LH):                                                       # the letters' sides, one wall for each straight run
        for dy, s in ((-1, CYAN_L), (1, CYAN_D)):
            x = 0
            while x < LW:
                if on(x, y) and not on(x, y + dy):
                    e = x
                    while e < LW and on(e, y) and not on(e, y + dy): e += 1
                    w = Y(y + (dy > 0)); p = [(X(x), w, ZL), (X(e), w, ZL), (X(e), w, ZP), (X(x), w, ZP)]
                    flat(T(p if dy < 0 else p[::-1]), s); x = e
                else: x += 1
    for x in range(LW):
        for dx in (-1, 1):
            y = SPLIT
            while y < LH:
                if on(x, y) and not on(x + dx, y):
                    e = y
                    while e < LH and on(x, e) and not on(x + dx, e): e += 1
                    w = X(x + (dx > 0)); p = [(w, Y(e), ZL), (w, Y(e), ZP), (w, Y(y), ZP), (w, Y(y), ZL)]
                    flat(T(p if dx > 0 else p[::-1]), CYAN); y = e
                else: y += 1

def rgba4(im):
    im = im.load(); o = bytearray()                                                  # the top row comes first (a console showed it upside down the other way)
    for ty in range(0, 256, 8):
        for tx in range(0, 256, 8):
            for k in range(64):
                r, g, b, a = im[tx + ((k & 1) | (k >> 1 & 2) | (k >> 2 & 4)), ty + ((k >> 1 & 1) | (k >> 2 & 2) | (k >> 3 & 4))]
                o += struct.pack('<H', (r * 15 + 127) // 255 << 12 | (g * 15 + 127) // 255 << 8 | (b * 15 + 127) // 255 << 4 | (a * 15 + 127) // 255)
    return bytes(o)

def model():
    b = bytearray(open(FLAT, 'rb').read()); g = lambda o: struct.unpack_from('<I', b, o)[0]
    def put(o, was, now, f='<I'):
        assert struct.unpack_from(f, b, o)[0] == was, 'this is not the model I know: %x is %x' % (o, g(o)); struct.pack_into(f, b, o, now)
    assert b[:4] == b'CGFX' and b[0x14f8:0x14fc] == b'IMAG' and len(V) < 65536
    vb = b''.join(struct.pack('<5f', *v) for v in V); ib = struct.pack('<%dH' % len(I), *I); ib += bytes(-len(ib) % 16)
    o_t = 0x1580; t = rgba4(tex); o_v = o_t + len(t); o_i = o_v + len(vb) + (-len(vb) % 16)
    del b[o_t:]; b += t + vb + bytes(-len(vb) % 16) + ib; b += bytes(-len(b) % 128)
    b[0x1500:o_t] = bytes(o_t - 0x1500)
    put(0xc, 0x11580, len(b)); put(0x14fc, 0x10088, len(b) - 0x14f8)
    put(0xe08, 0x1401, 0x1403); put(0xe00 + 0x10, 6, len(I) * 2); put(0xe14, 0x6ec, o_i - 0xe14)
    put(0xe48, 0x50, len(vb)); put(0xe4c, 0x6bc, o_v - 0xe4c)
    for o in (0x1024, 0x1048): put(o, 128, 256); put(o + 4, 256, 256)
    put(0x1050, 0x10000, len(t)); put(0x1054, 0x52c, o_t - 0x1054)
    put(0x1000, 5, 0)                                                   # the bone: no longer turned to the viewer
    put(0x9d0, 1, 3); put(0xa00, 0x76760000, 0x01010000)                # depth is written; nothing is see-through...
    put(0xd10, 0x10, 0x8061)                                            # ...but the picture's empty parts are left out
    struct.pack_into("<3f", b, 0xdc8, 29.0, 9.7, 29.0)                  # the box around it
    open(OUT + '/banner.cgfx', 'wb').write(b); print('model: %d corners, %d triangles, %d KB' % (len(V), len(I) // 3, len(b) // 1024))
if __name__ == '__main__':
    icon()
    if FLAT == '-':
        k = min(3, 240 // LW); still = Image.new('RGBA', (256, 128)); still.alpha_composite(hard.resize((LW * k, LH * k), Image.NEAREST), ((256 - LW * k) // 2, (128 - LH * k) // 2))
        still.save(OUT + '/banner.png')
    else:
        tex.save(OUT + '/banner_tex.png'); model()
