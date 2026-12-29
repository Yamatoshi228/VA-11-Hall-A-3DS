#!/usr/bin/env python3
"""Render text with a font stored in data.win (GameMaker 1.4 FONT chunk: glyph rectangles on a texture page)."""
import io, struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from gmwin import WinFile
from PIL import Image

class GameFont:
    def __init__(self, w, name):
        self.w = w
        ps = w.ptr_list('FONT')
        names = [w.cstr(w.u32(p)) for p in ps]
        p = ps[names.index(name)]
        d = [w.u32(p + 4 * i) for i in range(14)]
        self.size, self.first = d[2], d[5] & 0xFFFF
        self.last = d[6]
        tp = w.tpag()
        page_addr = {t['addr']: t for t in tp}
        self.tp = page_addr[d[7]]
        # glyph list: after scaleX/scaleY floats: count + pointers
        base = p + 4 * 10                       # name,dispname,size,bold,italic,range,last,tpag,scaleX,scaleY
        cnt = w.u32(base)
        self.glyphs = {}
        for i in range(cnt):
            g = w.u32(base + 4 + 4 * i)
            ch, x, y, gw, gh, shift, off = struct.unpack_from('<HHHHHhh', w.d, g)   # record: char, x, y, w, h, shift, offset
            self.glyphs[ch] = (x, y, gw, gh, shift, off)
        page = Image.open(io.BytesIO(w.texture_pngs()[self.tp['page']])).convert('RGBA')
        self.page = page

    def render(self, text, color=(255, 255, 255)):
        width = sum(self.glyphs.get(ord(c), (0, 0, 0, 0, 0, 0))[4] for c in text) + 4
        im = Image.new('RGBA', (max(1, width), self.size * 2), (0, 0, 0, 0))
        x = 0
        for c in text:
            g = self.glyphs.get(ord(c))
            if not g: continue
            gx, gy, gw, gh, shift, off = g
            if gw and gh:
                cell = self.page.crop((self.tp['x'] + gx, self.tp['y'] + gy, self.tp['x'] + gx + gw, self.tp['y'] + gy + gh))
                # glyph pixels are white with alpha: tint them
                tint = Image.new('RGBA', cell.size, color + (255,))
                tint.putalpha(cell.getchannel('A'))
                im.alpha_composite(tint, (x + off, 0))
            x += shift
        return im.crop(im.getbbox() or (0, 0, 1, 1))

if __name__ == '__main__':
    w = WinFile(sys.argv[1]); f = GameFont(w, sys.argv[2])
    print('size', f.size, 'range', f.first, f.last, 'glyphs', len(f.glyphs), 'A:', f.glyphs.get(65))
    bg = Image.new('RGBA', (200, 30), (0, 0, 0, 255)); t = f.render('Settings Jukebox Load Exit', (200, 200, 200)); bg.alpha_composite(t, (4, 6))
    bg.convert('RGB').resize((800, 120), Image.NEAREST).save('/tmp/fonttest.png')
