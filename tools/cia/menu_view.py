#!/usr/bin/env python3
"""Reads a banner.cgfx back, checks it, and draws it as the 3DS menu would at eight moments of its turn: menu_view.py <banner.cgfx> <out.png> [frames folder]"""
import sys, struct, math
import numpy as np
from PIL import Image
b = open(sys.argv[1], 'rb').read(); g = lambda o: struct.unpack_from('<I', b, o)[0]; rel = lambda o: o + g(o)
assert len(b) == g(0xc) and g(0x14fc) == len(b) - 0x14f8 and len(b) < 512 * 1024, 'sizes'
n, o = g(0xe48), rel(0xe4c); V = np.frombuffer(b, '<f4', n // 4, o).reshape(-1, 5); assert o + n <= len(b) and o % 4 == 0
I = np.frombuffer(b, '<u2', g(0xe10) // 2, rel(0xe14)).reshape(-1, 3); assert I.max() < len(V) and rel(0xe14) + g(0xe10) <= len(b) and g(0xe10) // 2 < 65536
h, w, to = g(0x1048), g(0x104c), rel(0x1054); assert g(0x1050) == h * w * 2 and to % 128 == 0 and to + h * w * 2 <= len(b)
R = np.abs(np.hypot(V[:, 0], V[:, 2])).max(); assert R < 18, 'would cut into the front of the picture while turning'
raw = np.frombuffer(b, '<u2', h * w, to); T = np.zeros((h, w, 4))
k = np.arange(64); tx = (k & 1) | (k >> 1 & 2) | (k >> 2 & 4); ty = (k >> 1 & 1) | (k >> 2 & 2) | (k >> 3 & 4); i = 0
for y in range(0, h, 8):
    for x in range(0, w, 8):
        v = raw[i:i + 64]; i += 64; T[y + ty, x + tx] = np.stack([(v >> s & 15) * 17 for s in (12, 8, 4, 0)], 1)
def draw(deg, W=400, H=240, SS=2):
    W *= SS; H *= SS; c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg)); P = V.copy(); P[:, 0] = V[:, 0] * c + V[:, 2] * s; P[:, 2] = -V[:, 0] * s + V[:, 2] * c
    f = (H / 2) / math.tan(math.radians(15)); z = 44.786 - P[:, 2]; sx = W / 2 + P[:, 0] * f / z; sy = H / 2 - (P[:, 1] + 1) * f / z
    img = np.zeros((H, W, 3)); img[:] = np.linspace(235, 200, H)[:, None, None]; Z = np.zeros((H, W)); back = 0
    for a, d, e in I:
        ax, ay, bx, by, cx, cy = sx[a], sy[a], sx[d], sy[d], sx[e], sy[e]; ar = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
        if ar >= 0: back += 1; continue                                  # seen from behind: left out, like on the console
        x0, x1, y0, y1 = max(0, int(min(ax, bx, cx))), min(W - 1, int(max(ax, bx, cx)) + 1), max(0, int(min(ay, by, cy))), min(H - 1, int(max(ay, by, cy)) + 1)
        if x1 < x0 or y1 < y0: continue
        X, Y = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
        l1 = ((X - ax) * (cy - ay) - (cx - ax) * (Y - ay)) / ar; l2 = ((bx - ax) * (Y - ay) - (X - ax) * (by - ay)) / ar; l0 = 1 - l1 - l2
        q = l0 / z[a] + l1 / z[d] + l2 / z[e]; u = (l0 * V[a, 3] / z[a] + l1 * V[d, 3] / z[d] + l2 * V[e, 3] / z[e]) / q; v = (l0 * V[a, 4] / z[a] + l1 * V[d, 4] / z[d] + l2 * V[e, 4] / z[e]) / q
        t = T[np.clip(((1 - v) * h).astype(int), 0, h - 1), np.clip((u * w).astype(int), 0, w - 1)]
        m = (l0 >= -1e-9) & (l1 >= -1e-9) & (l2 >= -1e-9) & (q > Z[y0:y1 + 1, x0:x1 + 1]) & (t[..., 3] >= 128)
        img[y0:y1 + 1, x0:x1 + 1][m] = t[m][:, :3]; Z[y0:y1 + 1, x0:x1 + 1][m] = q[m]
    return Image.fromarray(img.astype('uint8')).resize((W // SS, H // SS), Image.LANCZOS), back
if __name__ == '__main__':
    sheet = Image.new('RGB', (4 * 404, 2 * 244))
    for i, a in enumerate((0, 25, 55, 80, 115, 155, 180, 215)): im, bk = draw(a); sheet.paste(im, (i % 4 * 404, i // 4 * 244))
    sheet.save(sys.argv[2]); print('reads back right: %d corners, %d triangles, reach %.1f, %d KB' % (len(V), len(I), R, len(b) // 1024))
    if len(sys.argv) > 3:
        for i in range(40): draw(i * 9, SS=1)[0].save('%s/f%02d.png' % (sys.argv[3], i))
