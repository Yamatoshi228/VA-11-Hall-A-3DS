#!/usr/bin/env python3
"""Put a second language beside the first one.
  langpack.py <pack of the English game> <pack of the translated game> <build_data> [ru_words.tsv]
Both packs come from pack.py (the second one with --lang rus --tl rus).  Written into build_data:
  romfs/ru/        index, letters and texts of the translation, and words.txt for the words the app itself uses
  romfs/scripts/   the translated scripts
  gfx/<sheet>r     only the picture sheets that differ from the English ones; ru/index.txt points at them
The English letters get the translation's extra ones, so that its name can be shown in the settings."""
import hashlib, os, re, shutil, sys

en, to, out = sys.argv[1:4]
own = sys.argv[4] if len(sys.argv) > 4 else ''
G = lambda d, *n: os.path.join(d, 'gfx', *n)
R = lambda d, *n: os.path.join(d, 'romfs', *n)
read = lambda p: open(p, encoding='utf-8').read()
ru = R(out, 'ru')
os.makedirs(ru, exist_ok=True)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = text.encode('utf-8')
    if not os.path.exists(path) or open(path, 'rb').read() != data:       # an unchanged file keeps its date: nothing to rebuild
        open(path, 'wb').write(data)


def copy(src, dst):
    if not os.path.exists(dst) or open(src, 'rb').read() != open(dst, 'rb').read():
        shutil.copyfile(src, dst)


def sheet(d, name):
    lines = read(G(d, name)).split('\n')
    pics = [l for l in lines[1:] if l]
    return lines[0], pics, [hashlib.md5(open(G(d, p), 'rb').read()).hexdigest() for p in pics]


# ---- pictures
changed = []
for f in sorted(os.listdir(G(to))):
    if not f.endswith('.t3s') or f == 'font0.t3s':
        continue
    opts, pics, sums = sheet(to, f)
    if os.path.exists(G(en, f)) and sheet(en, f)[1:] == (pics, sums):
        continue
    name = f[:-4]
    changed.append(name)
    for p in pics:
        copy(G(to, p), G(out, 'ru_' + p))
    write(G(out, name + 'r.t3s'), opts + '\n' + ''.join('ru_%s\n' % p for p in pics))
rows = []
for l in read(R(to, 'index.txt')).split('\n'):
    c = l.split(' ')
    if c[0] == 'spr' and c[3] in changed:
        c[3] += 'r'
    rows.append(' '.join(c))
write(os.path.join(ru, 'index.txt'), '\n'.join(rows))


# ---- letters: each language has its own drawing of them; what one lacks comes from the other
def font(d):
    pics = sheet(d, 'font0.t3s')[1]
    head, *ls = [l for l in read(R(d, 'font.txt')).split('\n') if l]
    got = {}
    for l in ls:
        ch, idx, shift, off = map(int, l.split())
        got[ch] = (G(d, pics[idx]) if idx >= 0 else None, shift, off)
    return int(head), got, sheet(d, 'font0.t3s')[0]


def put_font(base, more, name, txt, prefix):
    h, a, opts = base
    _h, b, _o = more
    allg = dict(a); allg.update({k: v for k, v in b.items() if k not in a})
    names, rows = [], []
    for ch, (pic, shift, off) in sorted(allg.items()):
        if pic:
            copy(pic, G(out, '%sglyph_%d.png' % (prefix, ch)))
            names.append('%sglyph_%d.png' % (prefix, ch))
        rows.append('%d %d %d %d\n' % (ch, len(names) - 1 if pic else -1, shift, off))
    assert len(rows) <= 400, 'the app has room for 400 letters'
    write(G(out, name + '.t3s'), opts + '\n' + ''.join(n + '\n' for n in names))
    write(txt, '%d\n' % max(h, _h) + ''.join(rows))
    return set(allg)


fe, ft = font(en), font(to)
put_font(fe, ft, 'font0', R(out, 'font.txt'), '')
have = put_font(ft, fe, 'font0r', os.path.join(ru, 'font.txt'), 'ru_')

# ---- texts
for n in ('strings.txt', 'home.txt', 'news.txt', 'apps.txt', 'shmup.txt', 'popups.txt', 'orders.tsv', 'shop.tsv'):
    write(os.path.join(ru, n), read(R(to, n)))
words = {}
for l in read(R(to, 'words.txt')).split('\n'):
    if '\t' in l:
        k, v = l.split('\t', 1); words[k] = v
drinks = lambda d: {c[1]: c[0] for c in (l.split('\t') for l in read(R(d, 'drinks.tsv')).split('\n')[1:]) if len(c) > 2}
for i, name in drinks(en).items():                          # the few drinks that are not in the recipe book
    words.setdefault(name, drinks(to).get(i, name))
if own:
    for l in read(own).split('\n'):
        if '\t' in l and not l.startswith('//'):
            k, v = l.split('\t', 1); words[k] = v
write(os.path.join(ru, 'words.txt'), ''.join('%s\t%s\n' % kv for kv in sorted(words.items())))
n = 0
for dp, _dirs, fs in os.walk(R(to, 'scripts')):
    for f in fs:
        src = os.path.join(dp, f)
        write(R(out, 'scripts', os.path.relpath(src, R(to, 'scripts'))), read(src)); n += 1

# ---- can every letter be shown?
MAPPED = {0x201C, 0x201D, 0x2018, 0x2019, 0x2013, 0x2014, 0x2026, 0xA9, 0xFEFF, 9, 10, 13}      # main.c, next_char
missing = {}
for dp, _dirs, fs in list(os.walk(ru)) + list(os.walk(R(to, 'scripts'))):
    for f in fs:
        for c in set(re.sub(r'\[[^\]]*\]', '', read(os.path.join(dp, f)))):
            if ord(c) not in have and ord(c) not in MAPPED:
                missing.setdefault('U+%04X' % ord(c), set()).add(f)
print('second language: %d sheets differ (%s), %d words, %d scripts' % (len(changed), ' '.join(c for c in changed if not re.match(r'ae\d', c)), len(words), n))
print('letters without a picture:', {k: sorted(v)[:4] for k, v in missing.items()} or 'none')
