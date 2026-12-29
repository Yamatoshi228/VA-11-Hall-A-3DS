#!/usr/bin/env python3
"""Minimal GameMaker: Studio 1.4 (bytecode v15) data.win reader + GML disassembler.

Only reads what the 3DS port needs: strings, sprites (SPRT/TPAG), textures (TXTR),
audio (AUDO/SOND), rooms, objects, scripts and the CODE bytecode.
"""
import struct, sys

OPS = {
    0x07: 'conv', 0x08: 'mul', 0x09: 'div', 0x0A: 'rem', 0x0B: 'mod', 0x0C: 'add',
    0x0D: 'sub', 0x0E: 'and', 0x0F: 'or', 0x10: 'xor', 0x11: 'neg', 0x12: 'not',
    0x13: 'shl', 0x14: 'shr', 0x15: 'cmp', 0x45: 'pop', 0x86: 'dup', 0x9C: 'ret',
    0x9D: 'exit', 0x9E: 'popz', 0xB6: 'b', 0xB7: 'bt', 0xB8: 'bf', 0xBA: 'pushenv',
    0xBB: 'popenv', 0xC0: 'push', 0xC1: 'pushloc', 0xC2: 'pushglb', 0xC3: 'pushbltn',
    0x84: 'pushi', 0xD9: 'call', 0xFF: 'break',
}
TYPES = {0: 'd', 1: 'f', 2: 'i', 3: 'l', 4: 'b', 5: 'v', 6: 's', 7: 'inst', 8: 'del',
         9: 'undef', 0xA: 'u', 0xF: 'e'}
CMP = {1: '<', 2: '<=', 3: '==', 4: '!=', 5: '>=', 6: '>'}
INST = {0: 'self', -1: 'self', -2: 'other', -3: 'all', -4: 'noone', -5: 'global', -7: 'local'}


class WinFile:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        assert d[:4] == b'FORM', 'not a GameMaker data.win'
        size = self.u32(4)
        self.chunks = {}
        pos = 8
        while pos < 8 + size:
            name = d[pos:pos + 4].decode('latin1')
            ln = self.u32(pos + 4)
            self.chunks[name] = (pos + 8, ln)  # (data start, length)
            pos += 8 + ln
        g = self.chunks['GEN8'][0]
        self.bytecode_version = d[g + 1]
        self._strings = None

    # -- primitives
    def u32(self, o): return struct.unpack_from('<I', self.d, o)[0]
    def i32(self, o): return struct.unpack_from('<i', self.d, o)[0]
    def u16(self, o): return struct.unpack_from('<H', self.d, o)[0]
    def f32(self, o): return struct.unpack_from('<f', self.d, o)[0]

    def cstr(self, o):
        """String pointer -> str (length-prefixed string stored just before)."""
        n = self.u32(o - 4)
        return self.d[o:o + n].decode('utf8', 'replace')

    def ptr_list(self, chunk):
        o, _ = self.chunks[chunk]
        return [self.u32(o + 4 + 4 * i) for i in range(self.u32(o))]

    def names(self, chunk):
        return [self.cstr(self.u32(p)) for p in self.ptr_list(chunk)]

    # -- strings
    @property
    def strings(self):
        if self._strings is None:
            out = []
            for p in self.ptr_list('STRG'):
                n = self.u32(p)
                out.append(self.d[p + 4:p + 4 + n].decode('utf8', 'replace'))
            self._strings = out
        return self._strings

    # -- textures / audio
    def texture_pngs(self):
        ptrs = self.ptr_list('TXTR')
        offs = [self.u32(p + 4) for p in ptrs]
        end = self.chunks['AUDO'][0] - 8
        res = []
        for i, o in enumerate(offs):
            e = offs[i + 1] if i + 1 < len(offs) else end
            png = self.d[o:e]
            res.append(png[:png.rfind(b'IEND') + 8])
        return res

    def audio_blobs(self):
        res = []
        for p in self.ptr_list('AUDO'):
            n = self.u32(p)
            res.append(self.d[p + 4:p + 4 + n])
        return res

    # -- TPAG (texture page items): src rect on page, dest offset in sprite, page index
    def tpag(self):
        res = []
        for p in self.ptr_list('TPAG'):
            sx, sy, sw, sh, tx, ty, tw, th, rw, rh, page = struct.unpack_from('<HHHHHHHHHHH', self.d, p)
            res.append(dict(x=sx, y=sy, w=sw, h=sh, ox=tx, oy=ty, tw=tw, th=th, rw=rw, rh=rh, page=page, addr=p))
        return res

    def sprites(self):
        tp = {t['addr']: i for i, t in enumerate(self.tpag())}
        out = []
        for p in self.ptr_list('SPRT'):
            name = self.cstr(self.u32(p))
            w, h = self.u32(p + 4), self.u32(p + 8)
            # GMS1.4 SPRT: name,w,h,margins(4),transparent,smooth,preload,bboxmode,sepmasks,originX,originY,nframes,frames
            ox, oy = self.i32(p + 0x30), self.i32(p + 0x34)  # origin; frame count follows at +0x38
            nframes = self.u32(p + 0x38)
            frames = [tp.get(self.u32(p + 0x3C + 4 * k)) for k in range(nframes)]
            out.append(dict(name=name, w=w, h=h, ox=ox, oy=oy, frames=frames))
        return out

    # -- VARI / FUNC reference tables
    def _walk_refs(self, first, count, total_code_start):
        pass

    def build_refs_cache(self):
        if not hasattr(self, '_refs'):
            self._refs = self.build_refs()
        return self._refs

    def build_refs(self):
        """Return dict: absolute operand-word address -> symbol name."""
        refs = {}
        d = self.d
        # FUNC: count, then 12-byte entries (name, occurrences, first address)
        fo, fl = self.chunks['FUNC']
        n = self.u32(fo)
        for i in range(n):
            e = fo + 4 + 12 * i
            name = self.cstr(self.u32(e))
            occ = self.u32(e + 4)
            addr = self.u32(e + 8)
            for _ in range(occ):
                refs[addr + 4] = ('func', name)
                nxt = self.u32(addr + 4) & 0x00FFFFFF
                addr += nxt
        # VARI: 12-byte header, then 20-byte entries (name, instType, varId, occurrences, first address)
        vo, vl = self.chunks['VARI']
        e = vo + 12
        while e + 20 <= vo + vl:
            name = self.cstr(self.u32(e))
            itype = self.i32(e + 4)
            occ = self.u32(e + 12)
            addr = self.u32(e + 16)
            if occ and addr != 0xFFFFFFFF:
                for _ in range(occ):
                    refs[addr + 4] = ('var', name, itype)
                    nxt = self.u32(addr + 4) & 0x00FFFFFF
                    addr += nxt
            e += 20
        return refs

    # -- CODE
    def code_entries(self):
        co, _ = self.chunks['CODE']
        res = []
        for p in self.ptr_list('CODE'):
            name = self.cstr(self.u32(p))
            ln = self.u32(p + 4)
            locals_, args = self.u16(p + 8), self.u16(p + 10)
            start = p + 12 + self.i32(p + 12)
            res.append(dict(name=name, start=start, length=ln, locals=locals_, args=args & 0x7FFF))
        return res

    def disasm(self, entry, refs):
        d = self.d
        o, end = entry['start'], entry['start'] + entry['length']
        lines = []
        strs = self.strings
        while o < end:
            w = self.u32(o)
            op = w >> 24
            t1, t2 = (w >> 16) & 0xF, (w >> 20) & 0xF
            name = OPS.get(op, 'op%02x' % op)
            size = 4
            args = ''
            if op == 0x15:
                args = '.%s.%s %s' % (TYPES.get(t1, t1), TYPES.get(t2, t2), CMP.get((w >> 8) & 0xFF, '?'))
            elif op in (0xB6, 0xB7, 0xB8, 0xBA, 0xBB):
                off = w & 0x00FFFFFF
                if off & 0x00800000: off -= 0x01000000
                args = ' L%x' % (o + off * 4 - entry['start'])
            elif op in (0xC0, 0xC1, 0xC2, 0xC3):
                if t1 == 0xF:
                    v = w & 0xFFFF
                    if v & 0x8000: v -= 0x10000
                    args = '.e %d' % v
                else:
                    size = 4 + {0: 8, 3: 8}.get(t1, 4)
                    if t1 == 0:
                        args = '.d %r' % struct.unpack_from('<d', d, o + 4)[0]
                    elif t1 == 1:
                        args = '.f %r' % self.f32(o + 4)
                    elif t1 == 2:
                        args = '.i %d' % self.i32(o + 4)
                    elif t1 == 3:
                        args = '.l %d' % struct.unpack_from('<q', d, o + 4)[0]
                    elif t1 == 4:
                        args = '.b %d' % self.u32(o + 4)
                    elif t1 == 6:
                        args = '.s %r' % strs[self.u32(o + 4)]
                    elif t1 == 5:
                        args = '.v ' + self._ref(refs, o + 4, w)
            elif op == 0x84:
                v = w & 0xFFFF
                if v & 0x8000: v -= 0x10000
                args = ' %d' % v
            elif op == 0x45:  # pop
                if t1 == 0xF:
                    args = '.e.%s' % TYPES.get(t2, t2)
                else:
                    size = 8
                    args = '.%s.%s %s' % (TYPES.get(t1, t1), TYPES.get(t2, t2), self._ref(refs, o + 4, w))
            elif op == 0xD9:
                size = 8
                args = ' %s(%d)' % (self._ref(refs, o + 4, w), w & 0xFFFF)
            elif op in (0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14):
                args = '.%s.%s' % (TYPES.get(t1, t1), TYPES.get(t2, t2))
            elif op == 0x86:
                args = '.%s %d' % (TYPES.get(t1, t1), w & 0xFFFF)
            lines.append('%04x: %s%s' % (o - entry['start'], name, args))
            o += size
        return lines

    def _ref(self, refs, addr, w):
        r = refs.get(addr)
        if not r:
            return '?%x' % addr
        if r[0] == 'func':
            return r[1]
        it = r[2]
        scope = INST.get(it, 'obj%d' % it if it >= 0 else str(it))
        return '%s.%s' % (scope, r[1])


if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description='data.win tools')
    ap.add_argument('win')
    ap.add_argument('--disasm', metavar='REGEX', help='disassemble code entries whose name matches')
    ap.add_argument('--dump-code', metavar='DIR', help='write every code entry to DIR/<name>.asm')
    a = ap.parse_args()
    w = WinFile(a.win)
    print('bytecode version', w.bytecode_version, file=sys.stderr)
    refs = w.build_refs()
    import re, os
    ents = w.code_entries()
    if a.disasm:
        rx = re.compile(a.disasm)
        for e in ents:
            if rx.search(e['name']):
                print('==', e['name'], 'locals', e['locals'], 'args', e['args'])
                print('\n'.join(w.disasm(e, refs)))
    if a.dump_code:
        os.makedirs(a.dump_code, exist_ok=True)
        for e in ents:
            open(os.path.join(a.dump_code, e['name'] + '.asm'), 'w', newline='\n').write('\n'.join(w.disasm(e, refs)) + '\n')
        print('wrote', len(ents), 'entries', file=sys.stderr)
