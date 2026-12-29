#!/usr/bin/env python3
"""Render a host_sim draw log (one frame) to a PNG: top 400x240 + bottom 320x240, shown at 2x.
  render_log.py build_data sim.log FRAME out.png"""
import sys
from PIL import Image, ImageDraw, ImageFont
data, log, frame, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
SC = int(sys.argv[5]) if len(sys.argv) > 5 else 2     # output scale; 1 = native 3DS pixels, stacked top over bottom
sheets = {}
def sheet(n):
    if n not in sheets:
        names = [l.strip() for l in open('%s/gfx/%s.t3s' % (data, n)) if l.strip() and not l.startswith('--')]
        sheets[n] = names
    return sheets[n]
def col(h):
    v = int(h, 16); return (v & 255, (v >> 8) & 255, (v >> 16) & 255, v >> 24)
size = {0: (400, 240), 1: (320, 240)}
screens = {0: Image.new('RGBA', size[0]), 1: Image.new('RGBA', size[1])}
try: font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 16)
except Exception: font = ImageFont.load_default()
cur = 0; on = False; items = []
for l in open(log):
    if l.startswith('F '):
        n = int(l.split()[1])
        if on and n != frame: break
        on = n == frame; continue
    if not on: continue
    t = l.rstrip('\n').split(' ', 6)
    if t[0] == 'S': cur = int(t[1])
    elif t[0] == 'C': screens[int(t[1])] = Image.new('RGBA', size[int(t[1])], col(t[2]))
    elif t[0] == 'I' and t[1] != 'font0': items.append((float(t[5]), cur, 'I', t))
    elif t[0] == 'R': items.append((float(t[6]) if len(t) > 6 else 0.5, cur, 'R', t))
    elif t[0] == 'T': items.append((0.9, cur, 'T', l.rstrip('\n')))
for z, scr, kind, t in sorted(items, key=lambda i: i[0]):
    im = screens[scr]
    if kind == 'I':
        png = Image.open('%s/gfx/%s' % (data, sheet(t[1])[int(t[2])])).convert('RGBA')
        if len(t) > 6 and float(t[6]) < 1.0:
            png.putalpha(png.getchannel('A').point(lambda v: int(v * float(t[6]))))
        im.alpha_composite(png, (round(float(t[3])), round(float(t[4]))))
    elif kind == 'R':
        d = ImageDraw.Draw(im); x, y, w, h = (int(round(float(v))) for v in t[1:5])
        if w <= 0 or h <= 0: continue
        d.rectangle([x, y, x + w - 1, y + h - 1], fill=col(t[5]))
    else:
        p = t.split(' ', 6); x, y, sc, c, wrap = float(p[1]), float(p[2]), float(p[3]), col(p[4]), float(p[5])
        txt = p[6].replace('\\n', '\n'); d = ImageDraw.Draw(im); f = font.font_variant(size=max(8, int(30 * sc)))
        if wrap:   # crude word wrap
            words, lines, cur_l = txt.replace('\n', ' \n ').split(' '), [], ''
            for w_ in words:
                if w_ == '\n' or d.textlength(cur_l + ' ' + w_, font=f) > wrap * 1.0: lines.append(cur_l); cur_l = '' if w_ == '\n' else w_
                else: cur_l = (cur_l + ' ' + w_).strip()
            lines.append(cur_l); txt = '\n'.join(lines)
        d.multiline_text((x, y), txt, fill=c, font=f)
sheet_img = Image.new('RGB', (400 * SC, 240 * 2 * SC + 8), (60, 60, 60))
sheet_img.paste(screens[0].convert('RGB').resize((400 * SC, 240 * SC), Image.NEAREST), (0, 0))
sheet_img.paste(screens[1].convert('RGB').resize((320 * SC, 240 * SC), Image.NEAREST), (40 * SC, 240 * SC + 8))
sheet_img.save(out)
