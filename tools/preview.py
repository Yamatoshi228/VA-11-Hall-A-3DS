#!/usr/bin/env python3
"""Compose characters from build_data exactly like the 3DS viewer does, into a contact sheet."""
import sys
from PIL import Image
gfx = 'build_data/gfx/'
spr, chrs, faces = {}, {}, {}
for l in open('build_data/romfs/index.txt'):
    t = l.split()
    if not t or t[0] == '#': continue
    if t[0] == 'spr': spr[(t[1], int(t[2]))] = tuple(map(int, t[5:9]))
    elif t[0] == 'chr': chrs[t[1]] = t[2:]
    elif t[0] == 'face': faces[(t[1], t[2])] = t[3:]

def compose(obj, face='', lip=0, eye=0, scale=0.625):
    pre, body, lips, lx, ly, eyes, ex, ey = chrs[obj]
    f = faces.get((obj, face), ['-', '-', '-', '-'])
    bd, ov, lp, ey_ = f
    body = body if bd == '-' else bd
    lp = lips if lp == '-' else lp
    ey_ = eyes if ey_ == '-' else ey_
    im = Image.new('RGBA', (300, 260), (0, 0, 0, 0))
    ax, ay = 150, 235   # anchor = sprite origin point
    def put(name, frame, dx=0, dy=0):
        if name in ('-', 'none') or (name, frame) not in spr:
            if name not in ('-', 'none') and (name, 0) in spr: frame = 0
            else: return
        ox, oy, w, h = spr[(name, frame)]
        im.alpha_composite(Image.open(gfx + '%s_%d.png' % (name, frame)), (ax + ox + dx, ay + oy + dy))
    put(body, 0); put(ov, 0); put(ey_, eye, int(ex), int(ey)); put(lp, lip, int(lx), int(ly))
    return im

if __name__ == '__main__':
    rows = [('sprite_jill', ['', 'smile', 'surprise', 'sad', 'uh']), ('sprite_gil', ['', 'think', 'fucked', 'smile', 'sad']),
            ('sprite_dana', ['', 'smile', 'sad', 'angry', 'surprise'])]
    sheet = Image.new('RGBA', (300 * 5, 260 * 3), (24, 12, 40, 255))
    for r, (obj, fs) in enumerate(rows):
        for c, f in enumerate(fs):
            sheet.alpha_composite(compose(obj, f, lip=3 if c % 2 else 0), (c * 300, r * 260))
            print(obj, repr(f), faces.get((obj, f)))
    sheet.convert('RGB').save('compose.png')
