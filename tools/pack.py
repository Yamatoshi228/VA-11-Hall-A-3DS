#!/usr/bin/env python3
"""Convert your own VA-11 Hall-A install into data for the 3DS viewer.

  python3 tools/pack.py --win data.win --scripts scripts --out build_data [--scale 0.625] [--lang eng]

Output (all derived from YOUR copy of the game; do not redistribute it):
  <out>/gfx/*.png, *.t3s     sprite frames (scaled) + tex3ds sheet lists
  <out>/romfs/gfx/           (filled by `make`, via tex3ds)
  <out>/romfs/index.txt      sprite/character index
  <out>/romfs/drinks.tsv     drink table extracted from GML
  <out>/romfs/scripts/<lang> dialogue files (UTF-8, LF, no BOM)
  <out>/audio/*.ogg          optional (--audio)
"""
import struct
import argparse, io, os, re, shutil, sys
from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(__file__))
from gmwin import WinFile
import story as story_export

SHEET = 1024  # max PICA200 texture size


def code_map(w):
    refs = w.build_refs()
    ents = {e['name']: e for e in w.code_entries()}

    def text(name):
        e = ents.get('gml_' + name) or ents.get(name)
        return w.disasm(e, refs) if e else []
    return text


def _num(l):
    m = re.match(r'(?:pushi|push\.i) (-?\d+)$', l)
    return int(m.group(1)) if m else None


FACE = dict(body='-', overlay='-', lips='-', eyes='-')


def character_layers(text, obj, sprites):
    """Layer table for one `sprite_*` object, read from its Create/Draw events.

    body/eyes/lips come from Create. Draw picks, per face name (global.<prefix>face),
    an overlay sprite, an eyes variant and a lips variant; a face missing from a list uses
    the default (self.eyes / self.lips_spr), and 'none' means nothing is drawn for it."""
    cr = [l.split(': ', 1)[1] for l in text('Object_%s_Create_0' % obj)]
    d, prefix = {}, None
    for a, b in zip(cr, cr[1:]):
        m = re.match(r'pop\.v\.i self\.(spriteshow|lips_spr|lips_xoffset|lips_yoffset|eyes|eyes_xoffset|eyes_yoffset)$', b)
        if m and _num(a) is not None:
            d[m.group(1)] = _num(a)
        m = re.match(r'pop\.v\.[si] global\.(\w+?)(face|hide)$', b)
        if m and (prefix is None or m.group(2) == 'face'):
            prefix = m.group(1)
    if 'spriteshow' not in d or prefix is None:
        return None
    dr = [l.split(': ', 1)[1] for l in text('Object_%s_Draw_0' % obj)]
    faces, pend, seg = {}, [], 'lips'          # Draw order: silhouette, body, overlay, lips, eyes, steam
    part = 0                                   # 0 the black silhouette, 1 the body in colour, 2 what goes over a guest who is all there
    fades = any(a == 'push.v self.alpha' and c == 'cmp.i.v ==' for a, c in zip(dr, dr[2:]))
    def put(kind, spr):
        for f in pend:
            fc = faces.setdefault(f, dict(FACE))
            if fc[kind] == '-' or kind == 'overlay':      # of two rules for one face the first counts
                fc[kind] = spr
    for i, l in enumerate(dr):
        m = re.match(r"push\.s '(.*)'$", l)
        if m and 0 < i < len(dr) - 1 and dr[i + 1].startswith('cmp.s.v ==') \
                and re.match(r'pushglb\.v global\.\w*face$', dr[i - 1]):
            pend.append(m.group(1))
            continue
        if l == 'cmp.i.v ==' and i > 1 and dr[i - 2] in ('push.v self.alpha', 'push.v self.alpha2'):
            part = max(part, 1 if dr[i - 2].endswith('alpha') else 2)
        if l.startswith('call draw_sprite'):
            n = _num(dr[i - 2]) if dr[i - 1] == 'conv.i.v' else _num(dr[i - 1])
            ctx = ' '.join(dr[max(0, i - 14):i])
            kind = 'eyes' if 'eyes_yoffset' in ctx else 'lips' if 'lips_yoffset' in ctx else 'overlay'
            if n is not None and 0 <= n < len(sprites) and kind == 'overlay' and '_eyes_' in sprites[n]['name']:
                kind = 'eyes'
            if fades and part < 2:
                kind = 'body' if part and kind == 'overlay' else None        # Stella's ears are the app's own business
            if kind == 'eyes':
                seg = 'eyes'
            if kind is None:
                pend = []
                continue
            if n is not None and 0 <= n < len(sprites) and pend:
                put(kind, sprites[n]['name'])
            pend = []
        elif l.startswith('b ') and pend and dr[i - 1].startswith('bf'):
            # an empty rule, e.g. 'sad': the body already has eyes.  What it leaves out is what the next rule draws
            j = next(k for k in range(i, len(dr)) if dr[k].startswith('call draw_sprite'))
            put('lips' if 'lips_yoffset' in ' '.join(dr[max(0, j - 14):j]) else 'eyes', 'none')
            pend = []
    def name(k):
        return sprites[d[k]]['name'] if k in d and 0 <= d[k] < len(sprites) else '-'
    return dict(obj=obj, prefix=prefix, body=name('spriteshow'), lips=name('lips_spr'), eyes=name('eyes'),
                lipsx=d.get('lips_xoffset', 0), lipsy=d.get('lips_yoffset', 0),
                eyesx=d.get('eyes_xoffset', 0), eyesy=d.get('eyes_yoffset', 0), faces=faces)


# The language of the game's own texts: 'en', or for a translated data.win the suffix its scripts carry, such as 'rus'.
TL = 'en'
def tl(name):
    return name if TL == 'en' else re.sub(r'_eng?$', '_' + TL, name)


def script_strings(w, suffixes):
    """Every text the scripts ending in one of `suffixes` give to a variable: name -> text."""
    import ast
    out = {}
    for e in w.code_entries():
        if e['name'].startswith('gml_Script_') and e['name'].endswith(suffixes):
            ls = [l.split(': ', 1)[1] for l in w.disasm(e, w.build_refs_cache())]
            for a_, b_ in zip(ls, ls[1:]):
                m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s (?:global|self)\.(\w+)$', b_)
                if m and n:
                    out[n.group(1)] = ast.literal_eval(m.group(1))      # the last one counts: a script may start with its joke versions
    return out


GUARD_VARS = ('mod_aa', 'mod_ba', 'mod_ca', 'mod_da', 'mod_ea', 'age_a', 'otr_a', 'mixed_a', 'failed_a')


def guard_terms(lines):
    """Terms of an AND-chain guard: [(var, op, value)]. Handles `X op N`, `!X` and `X`."""
    terms = []
    for i, l in enumerate(lines):
        m = re.match(r'pushglb\.v global\.(\w+)$', l)
        if not m or i + 2 >= len(lines):
            continue
        v, n1, n2 = m.group(1), lines[i + 1], lines[i + 2]
        pm, cm = re.match(r'pushi (-?\d+)$', n1), re.match(r'cmp\.i\.v (\S+)$', n2)
        if pm and cm:
            terms.append((v, cm.group(1), pm.group(1)))
        elif n1 == 'conv.v.b' and n2 == 'not.b.d':
            terms.append((v, '==', '0'))
        elif n1 == 'conv.v.b':
            terms.append((v, '!=', '0'))
    return terms


def extract_drinks(text):
    """Parse drink_a into rules. Each `exit`-terminated block is one drink: the instructions
    before its first `bev_a` assignment are an AND-chain guard over the shaker state."""
    lines = [l.split(': ', 1)[1] for l in text('Script_drink_a')]
    push_s = re.compile(r"push\.s '(.*)'$")
    drinks, start = [], 0
    for i, l in enumerate(lines):
        if l != 'exit':
            continue
        blk = lines[start:i + 1]
        start = i + 1
        first = next((k for k, x in enumerate(blk) if x == 'pop.v.s global.bev_a'), None)
        if first is None:
            continue
        d = dict(conds=[t for t in guard_terms(blk[:first]) if t[0] in GUARD_VARS])
        for k, x in enumerate(blk):
            m = re.match(r'pop\.v\.(s|i) global\.(bev|bevid|flavor|kind|drinksize|alcohol|drinkscore)_a$', x)
            if m and k:
                pv = push_s.match(blk[k - 1]) or re.match(r'pushi (-?\d+)$', blk[k - 1])
                if pv:
                    d[m.group(2)] = pv.group(1)
        drinks.append(d)
    return drinks


def write_ui_layout(text, w, rom):
    """romfs/ui.txt: where the game puts its mixer controls (640x360 space), read from the objects'
    Create events and from the `amounts` draw event (ingredient grids and the shaker meter)."""
    names = w.names('OBJT')
    out = []
    for o in ['adl', 'bex', 'dlt', 'fln', 'krm', 'a_button', 'b_button', 'c_button', 'd_button', 'e_button',
              'shaker_a', 'slot1', 'slot2', 'reset_btn', 'mixw', 'otr_toggle', 'age_toggle', 'scorecount_obj']:
        ls = [l.split(': ', 1)[1] for l in text('Object_%s_Create_0' % o)]
        d = {}
        for a_, b_ in zip(ls, ls[1:]):
            m, n = re.match(r'pop\.v\.[id] self\.(x|y)$', b_), _num(a_)
            if m and n is not None:
                d[m.group(1)] = n
        if 'x' in d and 'y' in d:
            out.append('pos %s %d %d' % (o, d['x'], d['y']))
    sp = w.sprites()
    ls = [l.split(': ', 1)[1] for l in text('Object_amounts_Draw_0')]
    cond, grids = None, {}
    for i, l in enumerate(ls):
        m = re.match(r'pushglb\.v global\.(\w+)$', l)
        if m and i + 2 < len(ls) and ls[i + 2].startswith('cmp.i.v') and re.match(r'pushi (\d+)$', ls[i + 1]):
            cond = (m.group(1), int(ls[i + 1].split()[1]))
        if l.startswith('call draw_sprite(4)') and cond:
            a_, j = [], i - 1
            while len(a_) < 4:
                x = ls[j]; j -= 1
                if x.startswith('conv'):
                    continue
                mm = re.match(r'push(?:i|\.i|\.e) (-?\d+)$', x)
                a_.append(int(mm.group(1)) if mm else None)
            if cond[0] in ('mod_aa', 'mod_ba', 'mod_ca', 'mod_da', 'mod_ea', 'mod_slot_a') and cond[1] <= 10 \
                    and a_[0] is not None and sp[a_[0]]['name'] in ('a_on', 'b_on', 'c_on', 'd_on', 'e_on', 'slot_n'):
                grids.setdefault(cond[0], []).append((a_[2], a_[3]))
    for v, pts in grids.items():
        xs, ys = sorted({p[0] for p in pts}), sorted({p[1] for p in pts})
        out.append('grid %s %d %d %d %d %d' % (v, xs[0], ys[0], xs[1] - xs[0], ys[1] - ys[0], len(xs)))
    open(os.path.join(rom, 'ui.txt'), 'w', newline='\n').write('\n'.join(out) + '\n')
    print('ui layout lines:', len(out))


def jukebox_titles(text, w):
    """sound name -> the game's own song title, from the fullplaylist / fullplayliststrings lists in jukebox_list's Create."""
    import ast
    names = w.names('SOND')
    ls = [l.split(': ', 1)[1] for l in text('Object_jukebox_list_Create_0')]
    snd, tit = [], []
    for i, l in enumerate(ls):
        m = re.match(r'call ds_list_add\((\d+)\)', l)
        if not m:
            continue
        n = int(m.group(1))
        a, j = [], i - 1
        while j >= 0 and len(a) < n:
            x = ls[j]; j -= 1
            if x.startswith('conv'):
                continue
            mm, ms = re.match(r'push(?:i|\.i|\.e) (-?\d+)$', x), re.match(r"push\.s (.*)$", x)
            a.append(int(mm.group(1)) if mm else ast.literal_eval(ms.group(1)) if ms else x.split(' ', 1)[-1])
        if not a:
            continue
        if a[0] == 'global.fullplaylist':
            snd += [names[v] for v in a[1:] if isinstance(v, int) and 0 <= v < len(names)]
        elif a[0] == 'global.fullplayliststrings':
            tit += [v for v in a[1:] if isinstance(v, str)]
    # The two lists are in the same order but not one-to-one (placeholders, extras), so align them as sequences
    import difflib
    def norm(x): return re.sub(r'[^a-z0-9]', '', x.lower())
    def sim(a_, b_): return difflib.SequenceMatcher(None, norm(a_), norm(b_)).ratio()
    n_s, n_t, GAP = len(snd), len(tit), -0.25
    score = [[0.0] * (n_t + 1) for _ in range(n_s + 1)]
    for i in range(1, n_s + 1): score[i][0] = i * GAP
    for j in range(1, n_t + 1): score[0][j] = j * GAP
    for i in range(1, n_s + 1):
        for j in range(1, n_t + 1):
            score[i][j] = max(score[i - 1][j - 1] + (sim(snd[i - 1], tit[j - 1]) - 0.4), score[i - 1][j] + GAP, score[i][j - 1] + GAP)
    out, i, j = {}, n_s, n_t
    while i > 0 and j > 0:
        here = score[i - 1][j - 1] + (sim(snd[i - 1], tit[j - 1]) - 0.4)
        if abs(score[i][j] - here) < 1e-9:
            if tit[j - 1] and sim(snd[i - 1], tit[j - 1]) >= 0.45:
                out[snd[i - 1]] = tit[j - 1].replace('\t', ' ')
            i, j = i - 1, j - 1
        elif abs(score[i][j] - (score[i - 1][j] + GAP)) < 1e-9: i -= 1
        else: j -= 1
    return out, len(snd), len(tit), snd


def speaker_colors(text):
    """romfs/colors.txt rows: id r g b name, from obj_textbox's CMD_TEXTCOLOR_* ids and textbox_color_get."""
    ids = {}
    ls = [l.split(': ', 1)[1] for l in text('Object_obj_textbox_Create_0')]
    for a_, b_ in zip(ls, ls[1:]):
        m, n = re.match(r'pop\.v\.i self\.(CMD_TEXTCOLOR_\w+)$', b_), re.match(r'pushi (-?\d+)$', a_)
        if m and n:
            ids[m.group(1)] = int(n.group(1))
    raw = text('Script_textbox_color_get')
    addr, lines = [], []
    for l in raw:
        a_, ins = l.split(': ', 1)
        addr.append(int(a_, 16)); lines.append(ins)
    pos = {a_: i for i, a_ in enumerate(addr)}
    cols = {}
    for i, l in enumerate(lines):
        m = re.match(r'bt L([0-9a-f]+)$', l)
        if m and i >= 3 and lines[i - 1].startswith('cmp'):
            nm = re.match(r'push\.v self\.(CMD_TEXTCOLOR_\w+)$', lines[i - 2])
            if nm:
                j = pos.get(int(m.group(1), 16))
                for k in range(j, min(j + 6, len(lines))):
                    mm = re.match(r'push(?:\.i|i) (-?\d+)$', lines[k])
                    if mm:
                        cols[nm.group(1)] = int(mm.group(1)); break
    rows = sorted((ids[n], v & 255, (v >> 8) & 255, (v >> 16) & 255, n) for n, v in cols.items() if n in ids)
    return rows


def ogg_seconds(b):
    """Length of an Ogg Vorbis blob from the sample rate in its header and the last page's granule position."""
    i = b.find(b'\x01vorbis')
    rate = int.from_bytes(b[i + 12:i + 16], 'little') if i >= 0 else 44100
    j = b.rfind(b'OggS')
    gran = int.from_bytes(b[j + 6:j + 14], 'little', signed=True) if j >= 0 else 0
    return max(0.0, gran / rate)


def export_audio(w, out, titles=None):
    """Music (>= 25 s) goes to <out>/sdmc/3ds/va11ds/audio/ (about 200 MB: copy it to the SD card);
    short effects and jingles go to <out>/romfs/sfx/. <out>/romfs/audio.tsv indexes both."""
    names = w.names('SOND')
    blobs = w.audio_blobs()
    music_dir = os.path.join(out, 'sdmc', '3ds', 'va11ds', 'audio')
    sfx_dir = os.path.join(out, 'romfs', 'sfx')
    os.makedirs(music_dir, exist_ok=True); os.makedirs(sfx_dir, exist_ok=True)
    rows, mb = [], 0
    for i, p in enumerate(w.ptr_list('SOND')):
        b = blobs[w.i32(p + 32)]
        if b[:4] != b'OggS':
            continue                                   # (every sound of the game is Ogg Vorbis)
        secs = ogg_seconds(b)
        kind = 'music' if secs >= 25 or names[i] in ('better_luck_next_time', 'safe_haven_intro') else 'sfx'      # two short tunes
        open(os.path.join(music_dir if kind == 'music' else sfx_dir, names[i] + '.ogg'), 'wb').write(b)
        rows.append((kind, names[i], secs, len(b), (titles or {}).get(names[i], '')))
        mb += len(b) if kind == 'music' else 0
    with open(os.path.join(out, 'romfs', 'audio.tsv'), 'w', newline='\n') as f:
        f.write('kind\tname\tseconds\tbytes\ttitle\n')
        for r in sorted(rows, key=lambda r: (r[0] != 'music', r[1])):
            f.write('%s\t%s\t%.1f\t%d\t%s\n' % r)
    print('audio: %d music tracks (%.0f MB, copy %s to the SD card), %d effects' % (
        sum(r[0] == 'music' for r in rows), mb / 1e6, os.path.join(out, 'sdmc', '3ds'), sum(r[0] == 'sfx' for r in rows)))


def write_translated_strings(w, text, rom):
    """romfs/strings.txt in the language TL, and romfs/words.txt: the game's short English texts beside their translation
    (English<TAB>translation), which the app uses for the words that are written into it."""
    import ast
    en, to = script_strings(w, ('_en', '_eng')), script_strings(w, ('_' + TL,))
    # (the English script itself carries a few drinks in another language: their names come from whichever script has them all)
    for e in w.code_entries():
        if e['name'].startswith('gml_Script_ui_tl_'):
            got = script_strings(w, (e['name'],))
            if got.get('badtouch_str') == 'Bad Touch' and got.get('sweetdrinks_str') == 'Sweet Drinks':
                en.update({k: v for k, v in got.items() if k.endswith('_str')})
                break
    esc = lambda t: t.replace('\\', '/').replace('\r', '').replace('#', '\n').replace('\n', '\\n').replace('\t', ' ')
    keep = {k: k for k in to if re.match(r'(preintro\d+|title(new|load|settings|exit)|clicktostart_str|tod(message|truth|dare|picked|chose)|beer[123]|endstring[1-5]|(white|blue|pink)popend|ng[1-4])$', k)}
    keep.update({'date2%d' % i: 'enddate2%d' % i for i in range(6)})
    keep.update({k: 'book_' + k[:-4] for k in to if re.match(r'((abs|rum|tea|fed)(text)?|notebottle|searchby\w+)_str$', k)})
    keep.update(welcomeback='welcome', shopfunds='funds')
    rows = [(new, to[k].lstrip('#') if new == 'welcome' else to[k]) for k, new in keep.items() if k in to]
    dates = [ast.literal_eval(l.split(': ', 1)[1][7:]) for l in text('Script_tablet_date') if ': push.s ' in l]
    rows += [('date%d' % (i + 1), d) for i, d in enumerate(dates)]
    rows.append(('copyright', next((x for x in w.strings if 'Published by' in x and 'Games' in x), '')))
    with open(os.path.join(rom, 'strings.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for k, v in sorted(rows, key=lambda r: (len(r[0]), r[0])):
            f.write('%s\t%s\n' % (k, esc(v)))
    words = {}
    for k, v in en.items():
        if (k.endswith('_str') or re.match(r'result\d+$|grayresult$|shop(return|sold|abouttobuy|for)$|(prol|anna)chap|freebar$|annaask\d$', k)) and v.strip() and v.isascii() and to.get(k, v) != v:
            words.setdefault(esc(v), esc(to[k]))
    with open(os.path.join(rom, 'words.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for k in sorted(words):
            f.write('%s\t%s\n' % (k, words[k]))
    print('strings[%s]: %d, words: %d' % (TL, len(rows), len(words)))


def write_game_strings(w, text, rom):
    """romfs/strings.txt: the English title-screen and intro texts (key<TAB>text, newlines as \\n)."""
    if TL != 'en':
        return write_translated_strings(w, text, rom)
    import ast
    want = re.compile(r'^(preintro\d+|titlenew|titleload|titlesettings|titleexit|clicktostart_str)$')
    best = {}
    for e in w.code_entries():
        ls = [l.split(': ', 1)[1] for l in w.disasm(e, w.build_refs_cache())]
        found = {}
        for a_, b_ in zip(ls, ls[1:]):
            m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s global\.(\w+)$', b_)
            if m and n and want.match(n.group(1)):
                v = ast.literal_eval(m.group(1))
                if v:
                    found[n.group(1)] = v
        if len(found) > len(best.get('_', {})) and all(ord(c) < 128 or c in '\u2019\u201c\u201d\u2026' for v in found.values() for c in v):
            best['_'] = found; best['name'] = e['name']
    found = best.get('_', {})
    copy = next((x for x in w.strings if 'Published by' in x and 'Games' in x), '')
    saved = next((x for x in w.strings if 'safe to keep playing' in x), '')
    # the words around truth or dare and the beer counter, from the English script that sets them
    extra = re.compile(r'^(tod(message|truth|dare|picked|chose)|beer[123])$')
    for e in w.code_entries():
        ls = [l.split(': ', 1)[1] for l in w.disasm(e, w.build_refs_cache())]
        got = {}
        for a_, b_ in zip(ls, ls[1:]):
            m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s global\.(\w+)$', b_)
            if m and n and extra.match(n.group(1)):
                got[n.group(1)] = ast.literal_eval(m.group(1)).replace('#', '\n')
        if got.get('todtruth') == 'Truth' and got.get('beer1', '').startswith('Beers'):
            found.update(got)
            break
    # the dates of the endings and the talk after the credits
    for e in w.code_entries():
        ls = [l.split(': ', 1)[1] for l in w.disasm(e, w.build_refs_cache())]
        got = {}
        for a_, b_ in zip(ls, ls[1:]):
            m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s global\.(endstring[1-5]|date2[0-5]|(?:white|blue|pink)popend|ng[1-4]|(?:abs|rum|tea|fed)(?:text)?_str|notebottle_str|searchby\w+_str)$', b_)
            if m and n:
                got[n.group(1).replace('date', 'enddate')] = ast.literal_eval(m.group(1)).replace('#', '\n')
        if got.get('endstring1') == 'Did you have fun?':
            found.update({k: v for k, v in got.items() if k.startswith('endstring')})
        if got.get('enddate20', '').startswith('Wednesday\n'):
            found.update({k: v for k, v in got.items() if k.startswith('enddate')})
        if got.get('bluepopend') == 'Thank you for playing!':       # the break screen after the endings
            found.update({k: v for k, v in got.items() if k.endswith('popend')})
        if got.get('abs_str') == 'Absinthe' and got.get('searchbyname_str', '').startswith('Search'):      # the recipe book
            found.update({'book_' + k[:-4]: v for k, v in got.items() if k.endswith('_str')})
        if got.get('ng4', '').startswith('Click'):                   # the word of welcome before a new game
            found.update({k: v for k, v in got.items() if re.match(r'ng[1-4]$', k)})
        if 'ng4' in found and 'endstring1' in found and 'enddate20' in found and 'bluepopend' in found and 'book_abs' in found:
            break
    with open(os.path.join(rom, 'strings.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for k in sorted(found, key=lambda k: (len(k), k)):
            f.write('%s\t%s\n' % (k, found[k].replace('\\', '/').replace('\n', '\\n').replace('\t', ' ')))
        if copy:
            f.write('copyright\t%s\n' % copy.replace('\n', ' '))
        if saved:
            f.write('savedone\t%s\n' % saved.replace('\n', ' '))
        dates = []
        for x in w.strings:                                   # the phone's dates, one per day: "TUE 13/12", "WED 14/12", ...
            if re.match(r'^(MON|TUE|WED|THU|FRI|SAT|SUN) \d{1,2}/\d{1,2}$', x) and (not dates or dates[-1] != x):
                dates.append(x)
        for i_, d_ in enumerate(dates[:20]):
            f.write('date%d\t%s\n' % (i_ + 1, d_))
        wel = next((x for x in w.strings if x.strip('#').startswith('Welcome, ') and x.endswith('!')), '')
        if wel:
            f.write('welcome\t%s\n' % wel.replace('#', '').strip())
        fu = next((x for x in w.strings if x.startswith('Funds:')), '')
        if fu:
            f.write('funds\t%s\n' % fu)
    print('strings:', len(found), 'from', best.get('name', '?'))


# decorations bought in the shop: (flag set on purchase, room layer), in the order the game's show_room draws them
ROOM_LAYERS = [('shop_casitas', 'room_casitas_spr'), ('shop_maneki', 'room_maneki_spr'), ('shop_miki', 'room_miki_spr'), ('shop_poster', 'room_poster_spr'),
               ('shop_carts', 'room_book_spr'), ('shop_daruma', 'room_daruma_spr'), ('shop_y2k', 'room_y2k_spr'), ('shop_snatcher', 'room_snatcher_spr'),
               ('shop_christmas', 'room_christmas_spr'), ('shop_plant', 'room_plant_spr'), ('shop_crt', 'room_crt_spr'), ('shop_fan', 'room_fan_spr'),
               ('shop_beerlot', 'room_beer_spr'), ('shop_turing', 'room_rom_spr'), ('shop_banner', 'room_banner_spr'), ('shop_lamp', 'room_lamp_spr')]


def export_shop(w, text, rom, song_order):
    """romfs/shop.tsv: the 30 shop items (from shopbutton_* objects), the room layers they add, and which
    jukebox songs need which purchase (by running the game's song_unlock script)."""
    import ast
    from gmvm import execute, load_prog
    names = w.names('OBJT')
    L = lambda e: [l.split(': ', 1)[1] for l in text(e)]
    best = {}
    for e in w.code_entries():
        ls = L(e['name'][4:])
        found = {}
        for a_, b_ in zip(ls, ls[1:]):
            m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s global\.(shop(?:name|description)\d+)$', b_)
            if m and n:
                v = ast.literal_eval(m.group(1))
                if v:
                    found[n.group(1)] = v
        if len(found) > len(best) and all(ord(c) < 128 or c in '\u2019\u2026\u201c\u201d' for v in found.values() for c in v):
            best = found
    if TL != 'en':
        best = script_strings(w, ('_' + TL,))
    items = []
    for o in names:
        if not o.startswith('shopbutton_'):
            continue
        cr, st = L('Object_%s_Create_0' % o), L('Object_%s_Step_0' % o)
        price = next((_num(a_) for a_, b_ in zip(cr, cr[1:]) if b_ == 'pop.v.i self.price' and _num(a_) is not None), None)
        num = re.search(r'global\.shopname(\d+)', ' '.join(st))
        flag = [m.group(1) for a_, b_ in zip(st, st[1:]) for m in [re.match(r'pop\.v\.\w global\.(\w+)$', b_)] if m and a_ in ('pushi 1', 'conv.i.v') and m.group(1) != 'confirm']
        if price is None or not num or not flag:
            continue
        n = int(num.group(1))
        items.append((n, price, flag[0], best.get('shopname%d' % n, o[11:]), best.get('shopdescription%d' % n, '')))
    items.sort()
    # jukebox unlocks: the game's script decides per (page, slot); evaluate it with all flags off, then one at a time
    refs = w.build_refs_cache()
    prog = load_prog(w, refs, 'gml_Script_song_unlock')
    src = ' '.join(L('Script_song_unlock'))                 # the slot arrives in global.present_slot
    flags = [f for f in sorted(set(re.findall(r'global\.(\w+)', src))) if f not in ('cur_jukepage', 'present_slot')]
    def unlocked(page, slot, on):
        init = {f: 0 for f in flags}
        init.update({f: 1 for f in on})
        init.update(cur_jukepage=page, present_slot=slot)
        return {fx[-1][1] for _c, eff in execute(prog, init) for fx in [[x for x in eff if x[0] == 'ret']] if fx} == {1}
    songs = []
    for i, sname_ in enumerate(song_order):
        page, slot = i // 5, i % 5 + 1
        if unlocked(page, slot, []):
            songs.append((sname_, '-'))
        else:
            need = [f for f in flags if unlocked(page, slot, [f])]
            songs.append((sname_, need[0] if need else '?'))
    with open(os.path.join(rom, 'shop.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for n, price, flag, name, desc in items:
            f.write('item\t%d\t%d\t%s\t%s\t%s\n' % (n, price, flag, name.replace('\t', ' ').replace('\n', ' '), desc.replace('\t', ' ').replace('\r', '').replace('\n', ' ').replace('#', ' ')))
        for flag, sp in ROOM_LAYERS:
            f.write('layer\t%s\t%s\n' % (flag, sp))
        for sname_, need in songs:
            f.write('song\t%s\t%s\n' % (sname_, need))
    print('shop: %d items, %d songs (%d free, %d need a purchase, %d never sold)' % (
        len(items), len(songs), sum(s_[1] == '-' for s_ in songs), sum(s_[1] not in ('-', '?') for s_ in songs), sum(s_[1] == '?' for s_ in songs)))


def export_home_lines(text, rom):
    """romfs/home.txt: the Jill / Fore exchanges shown in the apartment (jillcomment1..24), '|' marking line breaks."""
    import ast
    ls = [l.split(': ', 1)[1] for l in text(tl('Script_introbanter_en'))]
    found = {}
    for a_, b_ in zip(ls, ls[1:]):
        m, n = re.match(r'push\.s (.*)$', a_), re.match(r'pop\.v\.s global\.jillcomment(\d+)$', b_)
        if m and n:
            found[int(n.group(1))] = ast.literal_eval(m.group(1)).replace('\r', '').replace('#', '\n').replace('\n', '|').replace('\t', ' ')      # '#' is the game's own line break
    with open(os.path.join(rom, 'home.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for k in sorted(found):
            f.write('%d\t%s\n' % (k, found[k]))
    print('home lines:', len(found))


def export_font(w, gfx, rom, index=2):
    """The game's dialogue font (FONT chunk) as one image per glyph plus a metrics table."""
    d = w.d
    ptr = w.ptr_list('FONT')[index]
    tx, ty = struct.unpack_from('<HH', d, w.u32(ptr + 28))
    page = struct.unpack_from('<H', d, w.u32(ptr + 28) + 20)[0]
    tex = Image.open(io.BytesIO(w.texture_pngs()[page])).convert('RGBA')
    n = w.u32(ptr + 40)
    files, rows, height = [], [], 0
    for k in range(n):
        g = w.u32(ptr + 44 + 4 * k)
        ch, x, y, gw, gh, shift, off = struct.unpack_from('<HHHHHhh', d, g)
        height = max(height, gh)
        idx = -1
        if gw and gh and ch != 32:
            name = 'glyph_%d.png' % ch
            tex.crop((tx + x, ty + y, tx + x + gw, ty + y + gh)).save(os.path.join(gfx, name))
            idx = len(files)
            files.append(name)
        rows.append('%d %d %d %d\n' % (ch, idx, shift, off))
    with open(os.path.join(gfx, 'font0.t3s'), 'w', newline='\n') as f:
        f.write('--atlas -f rgba8888 -z auto\n' + ''.join(x + '\n' for x in files))
    with open(os.path.join(rom, 'font.txt'), 'w', newline='\n') as f:
        f.write('%d\n' % height + ''.join(rows))
    print('font: %d glyphs, height %d' % (len(rows), height))


_fonts = {}
def chat_strip(w, msg, index):
    """One line of text in one of the game's fonts, as a picture."""
    if index not in _fonts:
        d, ptr = w.d, w.ptr_list('FONT')[index]
        tx, ty = struct.unpack_from('<HH', d, w.u32(ptr + 28))
        page = struct.unpack_from('<H', d, w.u32(ptr + 28) + 20)[0]
        tex = Image.open(io.BytesIO(w.texture_pngs()[page])).convert('RGBA')
        gl = {}
        for k in range(w.u32(ptr + 40)):
            ch, x, y, gw, gh, shift, off = struct.unpack_from('<HHHHHhh', d, w.u32(ptr + 44 + 4 * k))
            gl[ch] = (tex.crop((tx + x, ty + y, tx + x + gw, ty + y + gh)) if gw and gh else None, shift, off)
        _fonts[index] = gl
    gl, x, put = _fonts[index], 0, []
    for c in msg:
        if ord(c) not in gl:
            print('chat: no glyph for U+%04X in font %d' % (ord(c), index)); continue
        im, shift, off = gl[ord(c)]
        if im:
            put.append((im, x + off))
        x += shift
    left = min(0, min(px for _i, px in put))
    out = Image.new('RGBA', (max(px + i.width for i, px in put) - left, max(i.height for i, _px in put)), (255, 255, 255, 0))
    for i, px in put:
        out.alpha_composite(i, (px - left, 0))
    return out


def stream_messages(text):
    """The English lines each stream_<mood>_txt object chooses from."""
    import ast
    out = []
    for mood in ('yeah', 'pachi', 'w', 'no', 'boo', 'aw', 'aaa'):
        ls = [l.split(': ', 1)[1] for l in text('Object_stream_%s_txt_Create_0' % mood)]
        en = next((i for i, l in enumerate(ls) if l == "push.s '%s'" % TL), None)
        if en is None:                                # one list for everybody but the Asian fonts: the last one in the code
            end = max(i for i, l in enumerate(ls) if l.startswith('pop.v.v self.streamtxt'))
        else:
            end = next(i for i, l in enumerate(ls) if i > en and l.startswith('pop.v.v self.streamtxt'))
        n = int(re.match(r'call choose\((\d+)\)', ls[end - 1]).group(1))
        got = [ast.literal_eval(l[7:]) for l in ls[:end] if l.startswith('push.s ')][-n:]
        out.append((mood, got))
    print('chat:', ', '.join('%s %d' % (m, len(g)) for m, g in out))
    return out


def export_popups(w, rom):
    """romfs/popups.txt: the reminders Jill sees when she gets home (the game's room_popup_msg script).
    One line per case: day, conditions, bill text, what is on her mind."""
    import gmvm, story
    refs = w.build_refs()
    strings = {}
    for _c, fx in gmvm.execute(gmvm.load_prog(w, refs, tl('gml_Script_roompopup_tl_en')), {}, max_paths=50):
        for f in fx:
            if f[0] == 'set' and f[1].startswith('global.') and not isinstance(f[2], gmvm.Sym):
                strings.setdefault(f[1][7:], str(f[2]))
    prog = gmvm.load_prog(w, refs, 'gml_Script_room_popup_msg')
    rows = []
    for day in range(1, 20):
        for conds, fx in gmvm.execute(prog, dict(cur_day=day), max_paths=4000):
            got = {}
            for f in fx:
                if f[0] == 'set' and f[1] in ('self.deadline', 'self.distraction'):
                    got[f[1][5:]] = strings.get(str(f[2]).replace('global.', ''), '')
            terms = story.simplify([story.norm_cond(t, v) for t, v in conds if 'cur_day' not in t])
            row = '%d\t%s\t%s\t%s' % (day, ','.join(terms), got.get('deadline', ''), got.get('distraction', ''))
            if story.feasible(terms) and row not in rows:
                rows.append(row)
    with open(os.path.join(rom, 'popups.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(rows) + '\n')


def export_news(w, sprites, tpag, pages, gfx, rom):
    """The Augmented Eye: the home page and one picture per article (1:1), plus news.txt: which headlines and
    Jill comments each day shows, taken from the game's aa_control script."""
    import gmvm
    by = {s['name']: s for s in sprites}
    def picture(spr, fi, out):
        sp, t = by[spr], tpag[by[spr]['frames'][fi]]
        im = Image.new('RGBA', (sp['w'], sp['h']), (0, 0, 0, 255))
        im.alpha_composite(pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), (t['ox'], t['oy']))
        im.save(os.path.join(gfx, out + '.png'))
        with open(os.path.join(gfx, out + '.t3s'), 'w', newline='\n') as f:
            f.write('--atlas -f rgb565 -z auto\n%s.png\n' % out)
    picture('augmented_eye_base_spr', 0, 'aebase')
    for i in range(len(by['augmented_eye_long_base_spr']['frames'])):
        picture('augmented_eye_long_base_spr', i, 'ae%d' % i)
    refs = w.build_refs()
    strings = {}
    for name in (tl('gml_Script_headlines_en'), tl('gml_Script_introbanter_en'), 'gml_Object_strings_controller_Create_0'):
        for _conds, fx in gmvm.execute(gmvm.load_prog(w, refs, name), {'language': TL}, max_paths=200):
            for f in fx:
                if f[0] == 'set' and re.match(r'global\.(hl|aacomment|jillcomment)\d+$', f[1]) and not isinstance(f[2], gmvm.Sym):
                    strings.setdefault(f[1][7:], str(f[2]))
    prog = gmvm.load_prog(w, refs, 'gml_Script_aa_control')
    esc = lambda t: t.replace("\\'", "'").replace('\\"', '"').replace('\\r\\n', '\\n').replace('\r\n', '\\n').replace('\n', '\\n').replace('\t', ' ')
    rows = 0
    with open(os.path.join(rom, 'news.txt'), 'w', encoding='utf-8', newline='\n') as out:
        for day in range(1, 20):
            for conds, fx in gmvm.execute(prog, {'cur_day': day}):
                got = {f[1][7:]: str(f[2]) for f in fx if f[0] == 'set' and f[1].startswith('global.')}
                need = []
                for text_, truth in conds:
                    m = re.match(r'global\.(\w+) == (\d+)$', text_)
                    if m:
                        need.append('%s%s%s' % (m.group(1), '=' if truth else '!', m.group(2)))
                    elif 'distractioncheck' in text_:          # day 10: without the poster she has nothing to say about the news
                        assert day == 10
                        need.append('shop_poster%s1' % ('=' if truth != text_.startswith('!') else '!'))
                cols = [str(day), ','.join(need) or '-']
                for key in ('headline1', 'headline2', 'headline3', 'artcomment1', 'artcomment2', 'artcomment3'):
                    src = got.get(key, '').replace('global.', '')
                    t = strings.get(src, '')                    # '#' is the game's own line break; headlines are wrapped by the app
                    cols.append(esc(re.sub(' *# *', ' ', t) if key[0] == 'h' else t.replace('#', '\n')))
                out.write('\t'.join(cols) + '\n')
                rows += 1
    print('news: %d articles, %d day variants' % (len(by['augmented_eye_long_base_spr']['frames']), rows))


def export_apps(w, sprites, tpag, pages, gfx, rom):
    """The phone's other apps: one picture per page (danger/u/ du*, Kira Miki's blog mk*, Nanocamo nc*), the 16 wallpapers of the
    room (wall*), and apps.txt: the titles, what Jill thinks of each page, and Nanocamo's words."""
    import gmvm
    by = {s['name']: s for s in sprites}
    def sheet(im, out, fmt='rgb565'):
        im.save(os.path.join(gfx, out + '.png'))
        with open(os.path.join(gfx, out + '.t3s'), 'w', newline='\n') as f:
            f.write('--atlas -f %s -z auto\n%s.png\n' % (fmt, out))
    def picture(spr, fi, solid=True):
        sp, t = by[spr], tpag[by[spr]['frames'][fi]]
        im = Image.new('RGBA', (sp['w'], sp['h']), (0, 0, 0, 255 if solid else 0))
        im.alpha_composite(pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), (t['ox'], t['oy']))
        return im
    small = lambda im: im.convert('RGB').resize((184, 240), Image.LANCZOS)          # the pages with buttons at both ends: the whole page on the screen
    sheet(picture('dange_homepage1', 0), 'dubase')
    for i in range(1, len(by['dange_thread1']['frames'])):
        sheet(picture('dange_thread1', i), 'du%d' % i)
    sheet(picture('miki_homepage', 0), 'mkbase')
    for i in range(1, len(by['miki_entry']['frames'])):
        sheet(picture('miki_entry', i), 'mk%d' % i)
    sheet(small(picture('nanobase_spr', 0)), 'nc0')
    for i in range(1, 5):
        sheet(small(picture('nanobase_walls_spr', i)), 'nc%d' % i)
    sheet(small(picture('nanobase_table_spr', 0)), 'nc5')
    for i in (5, 6):                                                                # about, mascot: small print, so 1:1 without the empty edge
        sheet(picture('nanobase_walls_spr', i).crop((0, 7, 199, 247)), 'nc%d' % (i + 1))
    for i in range(16):
        sheet(picture('room_walls_spr', i, False), 'wall%d' % i, 'rgba5551')
    refs, got = w.build_refs(), {}
    for name in (tl('gml_Script_threadnames_en'), tl('gml_Script_mikiblog_en'), tl('gml_Script_introbanter_en'), 'gml_Object_strings_controller_Create_0'):
        for _c, fx in gmvm.execute(gmvm.load_prog(w, refs, name), {'language': TL}, max_paths=200):
            for f in fx:
                if f[0] == 'set' and re.match(r'global\.((threadname|threadcomment|mikiblog|mikicomment)\d+|jillcomment12)$', f[1]) and not isinstance(f[2], gmvm.Sym) and str(f[2]):
                    got.setdefault(f[1][7:], str(f[2]))
    got.update({k: v for k, v in script_strings(w, ('_' + TL,)).items() if k in ('nncmset', 'nncmapply', 'camoconfirm')})
    esc = lambda t: t.replace("\\'", "'").replace('\\"', '"').replace('\\r\\n', '\\n').replace('\r\n', '\\n').replace('\n', '\\n').replace('\t', ' ')
    title = lambda k: esc(re.sub(' *# *', ' ', got.get(k, '')))
    say = lambda k: esc(got.get(k, '').replace('#', '\n'))
    with open(os.path.join(rom, 'apps.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for i in range(1, 26):
            f.write('thread\t%d\t%s\t%s\n' % (i, title('threadname%d' % i), say('threadcomment%d' % i)))
        for i in range(1, 7):
            f.write('blog\t%d\t%s\t%s\n' % (i, title('mikiblog%d' % i), say('mikicomment%d' % i)))
        for i, k in enumerate(('nncmset', 'nncmapply', 'camoconfirm', 'jillcomment12')):
            assert got.get(k), k
            f.write('word\t%d\t%s\t\n' % (i, say(k)))
    print('apps: %d threads, %d blog pages' % (sum(1 for k in got if k.startswith('threadname')), sum(1 for k in got if k.startswith('mikiblog'))))


def export_shmup(w, rom):
    """shmup.txt: who waits where in the level of Model Warrior Julianne (kind 0-2 = the three enemies, 3 = the boss), and its words."""
    names = w.names('OBJT')
    kind = {'enemyCHILD': 0, 'enemyCHILD1': 1, 'enemyCHILD2': 2, 'boss': 3}
    p = w.ptr_list('ROOM')[w.names('ROOM').index('julianne_level')]
    ob = w.u32(p + 48)
    foes = []
    for k in range(w.u32(ob)):
        x, y, o = struct.unpack_from('<3i', w.d, w.u32(ob + 4 + 4 * k))
        if names[o] in kind:
            foes.append((x, y, kind[names[o]]))
    assert sum(f[2] == 3 for f in foes) == 1
    st = script_strings(w, ('_' + TL, '_eng' if TL == 'en' else '_' + TL))
    with open(os.path.join(rom, 'shmup.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for i, k in enumerate(('shooterprompt', 'shooteryes', 'shooterno', 'justice')):
            f.write('word\t%d\t%s\n' % (i, st[k].strip()))
        for x, y, k in sorted(foes):
            f.write('foe\t%d\t%d\t%d\n' % (k, x, y))
    print('shmup: %d enemies and the boss' % (len(foes) - 1))


def shelf_fits(sizes):
    """Rough shelf-pack check that `sizes` [(w,h)] fit in one SHEET x SHEET texture."""
    x = y = rowh = 0
    for w, h in sorted(sizes, key=lambda s: -s[1]):
        w, h = w + 2, h + 2
        if x + w > SHEET:
            x, y, rowh = 0, y + rowh, 0
        if y + max(rowh, h) > SHEET:
            return False
        x += w
        rowh = max(rowh, h)
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--win', required=True)
    ap.add_argument('--scripts', required=True, help='the game\'s scripts/ folder')
    ap.add_argument('--out', default='build_data')
    ap.add_argument('--scale', type=float, default=1.0, help='scale of the scene window art (330x241 -> 231x169 at 0.7); main.c SCALE must match')
    ap.add_argument('--lang', default='eng', help='script language folder(s), comma separated')
    ap.add_argument('--tl', default='en', help="language of the game's own texts: en, or the suffix a translated data.win uses, such as rus")
    ap.add_argument('--extra', default='', help='regex of extra sprite names to export')
    ap.add_argument('--skip-audio', action='store_true', help='do not export music and sound effects')
    a = ap.parse_args()
    global TL
    TL = a.tl

    w = WinFile(a.win)
    text = code_map(w)
    sprites = w.sprites()
    tpag = w.tpag()
    pages = [Image.open(io.BytesIO(p)).convert('RGBA') for p in w.texture_pngs()]
    by_name = {s['name']: s for s in sprites}
    chars = {}
    for o in w.names('OBJT'):
        if o.startswith('sprite_'):
            c = character_layers(text, o, sprites)
            if c:
                chars[o] = c
    # Sei's helmet: a body without a face
    chars['sprite_seimask'] = dict(obj='sprite_seimask', prefix='seimask', body='sei_mask_spr', lips='-', eyes='-', lipsx=0, lipsy=0, eyesx=0, eyesy=0, faces={})
    chars['sprite_anna']['faces'].pop('', None)            # her flicker is not a face: the app shows it now and then
    for f in ('sigh', 'sight'):                            # any word at all makes Art sigh
        chars['sprite_art']['faces'][f] = dict(FACE, body='art_spr_sigh', lips='art_lips_sigh', eyes='none')
    chars['sprite_kim']['faces']['murder'] = dict(FACE, body='kim_murder', lips='none', eyes='none')
    used = {'annew_glitch', 'annew_smallglitch'}          # Anna flickers
    used |= {'stella_ears', 'stella_ears_high', 'stella_ears_low', 'stella_proeye'}      # Stella's ears move, and one of her eyes is not her own
    chars['sprite_danamask'].update(lips='-', eyes='-')    # nothing moves on her mask
    for c in chars.values():
        used |= {c['body'], c['lips'], c['eyes']}
        for f in c['faces'].values():
            used |= set(f.values())
    used -= {'-', 'none'}
    # expressions the game picks by frame number: Anna's second face sheet, Dana's and Jill's eyes held on one frame
    ANNA_FACE = {'smugsmile': 0, 'sad': 1, 'sadhalf': 1, 'sadclosed': 1, 'away': 2, 'happy': 4}
    for f, k in ANNA_FACE.items():
        chars['sprite_anna']['faces'].setdefault(f, dict(FACE, eyes='none'))['overlay'] = 'annew_face%d' % k
    chars['sprite_dana']['faces']['closedsmile'] = dict(FACE, eyes='dana_eyes_shut')
    chars['sprite_jill']['faces']['think'] = dict(FACE, eyes='jill_eyes_aside')
    # ---- what to export, in three categories: scene art (scaled), mixer UI and recipe pages (1:1)
    UI = ['adelhyde', 'bronson', 'delta', 'flanergide', 'karmotrine',
          'adelhyde_off', 'bronson_off', 'delta_off', 'flanergide_off', 'karmotrine_off',
          'a_on', 'b_on', 'c_on', 'd_on', 'e_on', 'abig_on', 'bbig_on', 'cbig_on', 'dbig_on', 'ebig_on',
          'slot_n', 'slot_b', 'agesprite', 'icesprite', 'addendumbutt', 'shaker_spr',
          'slotsprite', 'slotout', 'slotdone', 'resetsprite', 'resetsprite_hover',
          'mixspriteno', 'mixspriteyes', 'mixspriteyes_hover', 'marcodefault',
          'adelhyde_hover', 'bronson_hover', 'delta_hover', 'flanergide_hover', 'karmotrine_hover',
          'shaker_nohit', 'shake_hover_spr', 'mixspriteno_hover', 'slotsprite_hover', 'slotdone_hover', 'slotoff', 'slotoff_hover', 'successtext', 'failtext',
          'shakerpulse_red', 'shakerpulse_yellow', 'shakerpulse_blue', 'shakerpulse_green', 'shakerpulse_cyan', 'shakerpulse_white']
    # the finished drink as the mixer shows it (the sprites drink_a picks)
    UI += ['abs_spr', 'rum_spr', 'tea_spr', 'fed_spr', 'flaming_moai_spr', 'sugar_sush_spr', 'sparkle_star_spr', 'blue_fairy_spr', 'fluffy_dream_spr',
           'sunshine_cloud_spr', 'moonblast_spr', 'gut_punch_spr', 'piledriver_spr', 'suplex_spr', 'marsblast_spr', 'crevice_spike_spr', 'beer_spr',
           'bleeding_jane_spr', 'badtouch_spr', 'brandtini_spr', 'cobalt_velvet_spr', 'fringe_weaver_spr', 'mercuryblast_spr', 'grizzly_temple_spr',
           'bloom_light_spr', 'zen_star_spr', 'piano_man_spr', 'piano_woman_spr', 'glitchbottle']
    BOOK = ['recipes']
    PHONE = ['saveintro_spr', 'savepage_spr', 'loadpage_spr', 'savehover_spr', 'loadhover_spr', 'saveslot_spr', 'return_spr', 'home_spr']   # Life Backup phone, drawn at 0.8
    PHONE += ['tablet_bg1_spr', 'candado_spr', 'clockicon_spr', 'addappicon_spr', 'addappsmall_spr', 'augmentedeyeicon_spr', 'ae_alert_spr', 'musicicon_spr', 'save_icon',
              'dangeruicon_spr', 'dange_alert_spr', 'mikiicon_spr', 'miki_alert_spr', 'nanocamo_spr']   # hub phone screens
    MUSIC = ['musichome_spr', 'nextmusic_spr', 'backmusic_spr', 'pause_spr', 'loop_spr', 'shuffle_spr',                # the phone's music player, drawn at 0.8
             'small_jukebox_spr', 'small_jukebox_pause_spr', 'loop_small_spr', 'shuffle_small_spr', 'previewload_spr']      # the bar's small player and the jukebox's note
    HUB = ['jillroom_default_spr', 'dialog_window_spr', 'jill_hoodie_spr', 'jillblink_spr', 'catbreath_spr', 'room_clothes_spr', 'room_kotatsu_spr',
           'shadows_spr', 'blackout_overlay', 'shopbutton'] + [sp for _f, sp in ROOM_LAYERS]                                # hub room and dialogue box, drawn at 0.75
    INVERT = {'return_spr', 'home_spr'}               # the game shows these as white icons on the black nav strip
    TITLE = ['citybase_ch2_spr', 'city_backdrop', 'jilltitle_spr', 'intrologo2', 'konbini_base_spr', 'konbini_tv_spr', 'barintro_spr', 'jilltitle_ngplus_spr']   # title screen + intro scenes, drawn full-screen at 0.625
    scene = ['barground', 'dialog_frame_spr'] + sorted(used)
    if a.extra:
        scene += [s['name'] for s in sprites if re.search(a.extra, s['name']) and s['name'] not in scene]
    TV = ['tvoff_spr', 'burrito_channel_spr', 'wk_channel_spr', 'dollar_channel_spr', 'news_channel_spr', 'yiik_channel_spr',
          'toku_channel_spr', 'mwj_channel_spr', 'hassy_channel_spr', 'ramen_channel_spr', 'wrestle_channel_spr']
    scene += TV + ['fan_spr', 'no_signal_spr', 'anna_channel', 'easter_egg_1', 'stream_cam', 'stream_daki', 'tipsy_gaby']
    cat_of = {n: 'scene' for n in scene}
    cat_of['break_skin'] = 'brk'
    cat_of['spr_textbox_arrow'] = 'ui'
    cat_of['dialog_frame_spr'] = 'ui'                   # also used outside the bar, where the bar's art is not loaded
    cat_of.update({'sukebanlogo': 'boot', 'yslogo': 'boot'})        # the two logos at launch
    cat_of['anna_cg'] = 'anna'                          # the room Anna's questions are asked in
    cat_of.update({n: 'ui' for n in UI})
    cat_of.update({n: 'book' for n in BOOK})
    cat_of.update({n: 'title' for n in TITLE})
    cat_of.update({n: 'phone' for n in PHONE})
    cat_of.update({n: 'mus' for n in MUSIC})
    cat_of.update({n: 'hub' for n in HUB})
    print('exporting %d sprites (%d characters)' % (len(cat_of), len(chars)))
    SCALES = {'scene': a.scale, 'ui': 1.0, 'book': 1.0, 'title': 0.625, 'phone': 0.8, 'mus': 0.8, 'hub': 1.0, 'brk': 1.0, 'anna': 1.0, 'boot': 1.0}      # 640x360 * 0.625 = 400x225 = the top screen; the 199x260 phone screen * 0.8 fits the bottom screen
    SPECIAL = {'small_jukebox_spr': 1.0, 'small_jukebox_pause_spr': 1.0, 'loop_small_spr': 1.0, 'shuffle_small_spr': 1.0, 'previewload_spr': 1.0, 'dialog_frame_spr': 400 / 412.0}          # the dialogue box spans the whole 400px top screen

    gfx = os.path.join(a.out, 'gfx')
    rom = os.path.join(a.out, 'romfs')
    os.makedirs(gfx, exist_ok=True)
    os.makedirs(rom, exist_ok=True)

    def canvas(name, fi):
        """A sprite frame on its full canvas (untrimmed)."""
        sp_, t = by_name[name], tpag[by_name[name]['frames'][fi]]
        im = Image.new('RGBA', (sp_['w'], sp_['h']), (0, 0, 0, 0))
        im.alpha_composite(pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), (t['ox'], t['oy']))
        return im

    frames = []  # (cat, sprite, frameno, filename, w, h, ox, oy)
    def add(cat, name, fi, im, scale, ox, oy):
        nw, nh = max(1, round(im.width * scale)), max(1, round(im.height * scale))
        im = im.convert('RGBa').resize((nw, nh), Image.LANCZOS).convert('RGBA') if (nw, nh) != im.size else im
        fn = '%s_%d.png' % (name, fi)
        im.save(os.path.join(gfx, fn))
        frames.append((cat, name, fi, fn, nw, nh, round(ox * scale), round(oy * scale)))

    # the full-screen pictures sit in the same framed box of the 640x360 game screen: cut it out and fill the 400x240 top screen
    BX, BY, BW, BH = 96, 26, 448, 201
    MOVED = {'dana_eyes_serious': (-34, -160)}           # the only eyes the game draws somewhere else than the body
    FULL = {'citybase_ch2_spr', 'city_backdrop', 'jilltitle_spr', 'jilltitle_ngplus_spr', 'konbini_base_spr', 'barintro_spr'}
    for name, cat in cat_of.items():
        s = by_name[name]
        if name == 'anna_cg':
            add(cat, name, 0, canvas(name, 0).crop((96, 26, 544, 227)).resize((400, 240), Image.NEAREST), 1.0, 0, 0)
            continue
        if name == 'break_skin':                          # the break screen is a whole 640x360 picture
            add(cat, name, 0, canvas(name, 0).resize((400, 240), Image.LANCZOS), 1.0, 0, 0)
            continue
        if cat == 'boot':                                 # 640x360 pictures, shown 400 wide
            add(cat, name, 0, canvas(name, 0).resize((400, 225), Image.LANCZOS), 1.0, 0, 0)
            continue
        sc = SPECIAL.get(name, SCALES[cat])
        if name == 'musichome_spr':                       # below its buttons and title the page is black
            add(cat, name, 0, canvas(name, 0).crop((0, 0, 199, 72)), sc, -s['ox'], -s['oy'])
            continue
        if name in FULL or name == 'konbini_tv_spr':
            for fi in range(len(s['frames'])):
                if name in ('citybase_ch2_spr', 'konbini_base_spr', 'barintro_spr'):      # the opening keeps the picture's shape: its text goes below
                    add(cat, name, fi, canvas(name, fi).crop((BX, BY, BX + BW, BY + BH)).resize((400, 180), Image.LANCZOS), 1.0, 0, 0)
                elif name in FULL:
                    add(cat, name, fi, canvas(name, fi).crop((BX, BY, BX + BW, BY + BH)).resize((400, 240), Image.NEAREST), 1.0, 0, 0)
                else:                                   # the TV is laid over the shop picture: same enlargement
                    im = canvas(name, fi)
                    add(cat, name, fi, im.resize((round(im.width * 400 / BW), round(im.height * 180 / BH)), Image.LANCZOS), 1.0, 0, 0)
            continue
        for fi, ti in enumerate(s['frames']):
            t = tpag[ti]
            if name == 'barground':                      # the game draws it at (11, 18); the scene window (330x241) starts at (18, 27)
                add(cat, name, fi, canvas(name, fi).crop((7, 9, 337, 250)), sc, 0, 0)
                continue
            crop = pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h']))
            if name in INVERT:
                px = crop.load()
                for yy in range(crop.height):
                    for xx in range(crop.width):
                        r_, g_, b_, a_ = px[xx, yy]
                        px[xx, yy] = (255 - r_, 255 - g_, 255 - b_, a_)
            # position of the cropped frame relative to the sprite's origin (GameMaker draws origin at x,y)
            mx, my = MOVED.get(name, (0, 0))
            add(cat, name, fi, crop, sc, t['ox'] - s['ox'] + mx, t['oy'] - s['oy'] + my)
    ac = chars['sprite_anna']
    for k in sorted(set(ANNA_FACE.values())):
        add('scene', 'annew_face%d' % k, 0, canvas('annew_faces', k), a.scale, ac['eyesx'], ac['eyesy'] - 22)
    for n, src in (('dana_eyes_shut', 'dana_eyes'), ('jill_eyes_aside', 'jill_eyes')):
        t, sp_ = tpag[by_name[src]['frames'][1]], by_name[src]
        add('scene', n, 0, pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), a.scale, t['ox'] - sp_['ox'], t['oy'] - sp_['oy'])
    # what the viewers write under Streaming-chan's show: every message in each of the three sizes, as pictures
    for mood, msgs in stream_messages(text):
        for i, m in enumerate(msgs):
            for z in range(3):
                add('chat', 'chat_' + mood, i * 3 + z, chat_strip(w, m, 11 + z), 1.0, 0, 0)
    # what CALiCOMP shows when it starts, letter by letter, and when it shuts down
    first = canvas('bumper1_spr', 0).convert('RGB').resize((400, 240), Image.LANCZOS)
    add('bump', 'bumper1', 0, first, 1.0, 0, 0)
    for fi in range(1, len(by_name['bumper1_spr']['frames'])):
        im = canvas('bumper1_spr', fi).convert('RGB').resize((400, 240), Image.LANCZOS)
        b = ImageChops.difference(im, first).getbbox() or (0, 0, 1, 1)
        add('bump', 'bumper1', fi, im.crop(b), 1.0, b[0], b[1])
    add('bump', 'bumper2', 0, canvas('bumper2_spr', 0).convert('RGB').resize((400, 240), Image.LANCZOS), 1.0, 0, 0)
    # control-panel background = the right-hand part of the window chrome
    add('ui', 'panelbg', 0, canvas('frame_sprite', 0).crop((353, 90, 627, 272)), 1.0, 0, 0)

    # above the panel: the game's title plate, and the CALiCOMP badge out of the recipe book's backdrop
    add('ui', 'mixhead', 0, canvas('frame_sprite', 0).crop((353, 32, 627, 90)), 1.0, 0, 0)
    add('ui', 'mixlogo', 0, canvas('recipe_bg', 0).crop((342, 8, 410, 65)), 1.0, 0, 0)

    add('ui', 'mixlogo', 1, canvas('recipe_bg_2', 0).crop((342, 8, 410, 65)), 1.0, 0, 0)      # the book's other look, a prize of the game on the CRT

    # Model Warrior Julianne, the game on the CRT console: shown at 3/4, so that its 480x320 picture is 360x240 on the top screen
    J = 0.75
    def shmup(name, fi, im, ox, oy):                      # cut down to what is drawn; the origin stays where the game has it
        im = im.convert('RGBa').resize((round(im.width * J), round(im.height * J)), Image.LANCZOS).convert('RGBA')
        b = im.getbbox() or (0, 0, 1, 1)
        add('jul', 'jl_' + name, fi, im.crop(b), 1.0, b[0] - ox * J, b[1] - oy * J)
    by_addr = {t['addr']: t for t in tpag}
    bgs = {w.cstr(w.u32(q)): by_addr[w.u32(q + 16)] for q in w.ptr_list('BGND')}
    for n, b in enumerate(('clouds', 'background0', 'trees2', 'trees')):
        t = bgs[b]
        im = Image.new('RGBA', (t['rw'], t['rh']), (0, 0, 0, 0))
        im.alpha_composite(pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), (t['ox'], t['oy']))
        im = im.resize((480, 270), Image.LANCZOS).crop((0, 15, 480, 255))      # whole width: it goes round
        add('jul', 'jl_bg', n, im, 1.0, 0, 0)
    for out, spr in (('player', 'sprplayer'), ('shot', 'sprbullet'), ('ball', 'enemybullet'), ('eflash', 'enemyflash2'), ('hit', 'enemyFLASHspr'), ('boss', 'bossgirl_anim'),
                     ('bossflash', 'bossflash'), ('boom', 'sprEXPLOSION2'), ('heart', 'hato'), ('pink', 'juliannetrans'), ('dark', 'test1'), ('tile', 'tile_title')):
        s = by_name[spr]
        for fi in range(len(s['frames'])):
            im = canvas(spr, fi)
            if out in ('pink', 'dark', 'tile', 'eflash'):      # whole squares
                add('jul', 'jl_' + out, fi, im.resize((round(im.width * J), round(im.height * J)), Image.NEAREST if out in ('pink', 'dark') else Image.LANCZOS), 1.0, -s['ox'] * J, -s['oy'] * J)
            else:
                shmup(out, fi, im, s['ox'], s['oy'])
            if out == 'boom':                                  # the same blast to the left
                shmup('boomleft', fi, im.transpose(Image.FLIP_LEFT_RIGHT), s['w'] - s['ox'], s['oy'])
    for fi, spr in enumerate(('sprENEMY', 'enemyCHILD3spr', 'enemyCHILD2spr')):
        add('jul', 'jl_enemy', fi, canvas(spr, 0).resize((24, 24), Image.LANCZOS), 1.0, -12, -12)
    # the title without its keyboard lines, and the lost girl; what the buttons do is written by the app
    ti = canvas('title_spr', 0)
    shmup('title', 0, ti.crop((80, 60, 560, 200)), 0, -40)
    lost = canvas('juliover', 0)
    shmup('lost', 0, lost.crop((80, 20, 560, 200)), 0, 0)
    add('jul', 'jl_lost', 1, lost.crop((220, 208, 420, 241)), 1.0, 80, 142)      # its words stay as large as they are

    # the other look of the panel, when Anna plays with it
    for n, y0, y1 in (('panelalt', 90, 272), ('headalt', 32, 90)):
        im = Image.new('RGBA', (274, y1 - y0), (0, 0, 0, 255))
        im.alpha_composite(canvas('alt_frame_spr', 0).crop((353, y0, 627, y1)))
        add('ui', n, 0, im, 1.0, 0, 0)

    # pictures that come over the scene; loaded only for the scenes that use them
    for n in ('annapants_minicg_spr', 'dorojust_minicg_spr', 'almashout_minicg_spr', 'annaid_spr'):
        im = canvas(n, 0)
        add('pic', n, 0, im, 1.0, -(im.width // 2), -(im.height // 2))
    for n, box in (('hacktop', (18, 27, 348, 268)), ('hackbottom', (353, 32, 627, 272))):     # Alma's hack: the scene part and the panel part
        for fi in range(16):
            add('hack', n, fi, canvas('hack_spr', fi).crop(box), 1.0, 0, 0)
    add('anna', 'annacrutch_cg', 0, canvas('annacrutch_cg', 0), 240 / 333.0, 0, 0)
    add('anna', 'pulse_truth', 0, canvas('pulse', 0), 240 / 333.0, 0, 0)

    # the recipe book: its window, its welcome page (and Alma's joke on it), the arrows that turn pages
    for n in ('recipe_window', 'recipe_intro', 'recipe_intro_alma'):
        add('book', n, 0, canvas(n, 0), 1.0, 0, 0)
    ar = canvas('shop_arrow_spr', 0)
    for fi in range(2):                                   # the shop front, lit and dark, without most of its empty rim; and the shop's arrows
        add('hub', 'shopfront', fi, canvas('shop_bg_spr', fi).crop((0, 9, 276, 157)), 1.0, 0, 0)
    for fi in range(2):
        add('hub', 'shoparrow', fi, ar if fi else ar.transpose(Image.FLIP_LEFT_RIGHT), 1.0, 0, 0)
    add('book', 'bookarrow', 0, ar.transpose(Image.FLIP_LEFT_RIGHT), 1.0, 0, 0)
    add('book', 'bookarrow', 1, ar, 1.0, 0, 0)

    # days 6 and 13 outside the bar: balcony, truth or dare, video calls
    for n in ('outside_base', 'outside_jilldrink', 'outside_jilldrunk', 'outside_danablink', 'outside_danadrink',
              'drinkbutton_idle', 'drinkbutton_pressed', 'openbutton_idle', 'openbutton_pressed', 'out_of_beer'):
        for fi, ti in enumerate(by_name[n]['frames']):
            t = tpag[ti]
            add('sun', n, fi, pages[t['page']].crop((t['x'], t['y'], t['x'] + t['w'], t['y'] + t['h'])), 1.0, t['ox'], t['oy'])
    add('sun', 'beermonitor', 0, canvas('outside_frame', 0).crop((360, 34, 602, 188)), 1.0, 0, 0)
    add('sun', 'todtop', 0, canvas('tod_frame', 0).crop((0, 0, 640, 250)), 0.625, 0, 0)
    add('sun', 'todbanner', 0, canvas('tod_banner', 0), 0.625, 0, 0)
    add('sun', 'callbg', 0, canvas('codec_bg', 0).crop((80, 58, 560, 213)), 400 / 480.0, 0, 0)
    for n in ('jills2', 'rads2', 'danas2', 'gils2', 'doros2', 'almas2'):
        im = canvas(n, 0)
        add('sun', n, 0, im, 1.0, -39, -39)
        add('sun', 'sm_' + n, 0, im, 0.625, -39, -39)
        if n != 'rads2':
            add('sun', 'call_' + n, 0, im, 400 / 480.0, -39, -39)
    add('sun', 'call_sei_codec', 0, canvas('sei_codec', 0), 400 / 480.0, -39, -39)
    add('sun', 'sm_pulse', 0, canvas('pulse', 0), 0.625, -42, -42)
    add('sun', 'call_pulse', 0, canvas('pulse', 0), 400 / 480.0, -42, -42)
    for n in ('codec_cigars_spr', 'codec_pic_spr', 'codec_fore_spr', 'codec_letter_spr', 'codec_chewedletter_spr'):
        add('sun', n, 0, canvas(n, 0), 400 / 480.0, -80, -55)
    # the cards of chapters 2 and 3
    for n in ('citybase_ch2_spr', 'citybase_ch2_snow', 'moon_spr', 'jillmoon_spr'):
        for fi in range(len(by_name[n]['frames'])):
            add('chap', 'card_' + n, fi, canvas(n, fi).crop((BX, BY, BX + BW, BY + BH)).resize((400, 180), Image.LANCZOS), 1.0, 0, 0)

    # the endings, the game over screen, and the credits: its letters are too small to shrink, so the two columns move closer together
    for n in ('alma_and_jill_spr', 'curry_spr', 'concert_spr', 'hair_spr', 'anna_doro_spr', 'vacation_spr', 'game_over_spr'):
        for fi in range(len(by_name[n]['frames'])):
            add('end', n, fi, canvas(n, fi).crop((BX, BY, BX + BW, BY + BH)).resize((400, 180), Image.LANCZOS), 1.0, 0, 0)
    src, roll = canvas('credits_spr', 0), Image.new('RGBA', (400, 1878), (255, 255, 255, 255))
    for y0, y1, parts in ((0, 340, ((120, 520, 0),)), (340, 1190, ((80, 256, 8), (368, 568, 196))), (1190, 1878, ((120, 520, 0),))):
        for x0, x1, dx in parts:
            roll.alpha_composite(src.crop((x0, y0, x1, y1)), (dx, y0))
    for i in range(2):
        add('cred', 'credits_roll', i, roll.crop((0, i * 939, 400, (i + 1) * 939)), 1.0, 0, 0)
    add('cred', 'credits_thanks', 0, canvas('peluche_spr', 0).crop((220, 150, 420, 220)), 1.0, 0, 0)

    # split each category into sheets that each fit one 1024x1024 texture
    groups = []   # (sheetname, [frames])
    for cat in ('scene', 'ui', 'book', 'title', 'phone', 'mus', 'hub', 'brk', 'bump', 'anna', 'boot', 'sun', 'chap', 'end', 'cred', 'pic', 'hack', 'chat', 'jul'):
        cur, n = [], 0
        for f in [f for f in frames if f[0] == cat]:
            if not shelf_fits([(g[4], g[5]) for g in cur + [f]]):
                groups.append(('%s%d' % (cat, n), cur)); cur, n = [], n + 1
            cur.append(f)
        if cur:
            groups.append(('%s%d' % (cat, n), cur))

    with open(os.path.join(rom, 'index.txt'), 'w', newline='\n') as idx:
        idx.write('# spr <name> <frame> <sheet> <index> <ox> <oy> <w> <h> | chr <obj> <prefix> <body> <lips> <lx> <ly> <eyes> <ex> <ey> | face <obj> <name> <body> <overlay> <lips> <eyes>  (- = default, none = hidden)\n')
        for sheet, g in groups:
            with open(os.path.join(gfx, sheet + '.t3s'), 'w', newline='\n') as t3s:
                t3s.write('--atlas -f %s -z auto\n' % ('rgba4' if sheet.startswith('book') else 'etc1' if sheet.startswith('hack') else 'la4' if sheet.startswith('chat') else 'rgba5551' if sheet.startswith(('scene', 'pic', 'bump')) else 'rgba'))
                for k, f in enumerate(g):
                    t3s.write(f[3] + '\n')
                    idx.write('spr %s %d %s %d %d %d %d %d\n' % (f[1], f[2], sheet, k, f[6], f[7], f[4], f[5]))
        for o, c in sorted(chars.items()):
            idx.write('chr %s %s %s %s %d %d %s %d %d\n' % (o, c['prefix'], c['body'], c['lips'], round(c['lipsx'] * a.scale),
                      round(c['lipsy'] * a.scale), c['eyes'], round(c['eyesx'] * a.scale), round(c['eyesy'] * a.scale)))
            for fname, fv in sorted(c['faces'].items()):
                idx.write('face %s %s %s %s %s %s\n' % (o, fname, fv['body'], fv['overlay'], fv['lips'], fv['eyes']))
    export_font(w, gfx, rom)
    export_news(w, sprites, tpag, pages, gfx, rom)
    export_apps(w, sprites, tpag, pages, gfx, rom)
    export_popups(w, rom)
    export_shmup(w, rom)
    print('sheets:', ', '.join('%s(%d)' % (n, len(g)) for n, g in groups))
    write_ui_layout(text, w, rom)
    write_game_strings(w, text, rom)

    drinks = extract_drinks(text)
    with open(os.path.join(rom, 'drinks.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('name\tid\tflavor\tkind\tsize\talcohol\tscore\tconds\n')
        for d in drinks:
            conds = ','.join('%s%s%s' % (v if v.startswith('mod_') else v[:-2], op, n)
                             for v, op, n in d['conds'])
            f.write('\t'.join([d.get('bev', ''), d.get('bevid', ''), d.get('flavor', ''), d.get('kind', ''),
                              d.get('drinksize', ''), d.get('alcohol', ''), d.get('drinkscore', ''), conds]) + '\n')
    print('drinks:', len(drinks))

    story_export.main(a.win, rom, a.tl)      # story.tsv (day/mix scripts) + orders.tsv

    for lang in a.lang.split(','):
        n = 0
        for dp, _, fs in os.walk(os.path.join(a.scripts, lang)):
            for fn in fs:
                if not fn.endswith('.txt'):
                    continue
                src = os.path.join(dp, fn)
                rel = os.path.relpath(src, a.scripts)
                dst = os.path.join(rom, 'scripts', rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                data = open(src, 'rb').read().decode('utf-8-sig', 'replace').replace('\r\n', '\n').replace('\r', '\n')
                open(dst, 'w', encoding='utf-8', newline='\n').write(data)
                n += 1
        print('scripts[%s]: %d files' % (lang, n))

    titles, ns_, nt_, song_order = jukebox_titles(text, w)
    print('jukebox titles: %d sounds, %d titles, %d matched' % (ns_, nt_, len(titles)))
    export_shop(w, text, rom, song_order)
    export_home_lines(text, rom)
    if not a.skip_audio:
        export_audio(w, a.out, titles)
    crow = speaker_colors(text)
    with open(os.path.join(rom, 'colors.txt'), 'w', newline='\n') as cf:
        for r_ in crow:
            cf.write('%d %d %d %d %s\n' % r_)
    print('speaker colors:', len(crow))


if __name__ == '__main__':
    main()
