#!/usr/bin/env python3
"""Compare the recipe book's lists (names, order, pages) with the game's own code.
  bookvm.py data.win book_cli [rus]        rus: against the translated game, which lists the drinks by their Russian names"""
import ast, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gmwin import WinFile
w = WinFile(sys.argv[1]); refs = w.build_refs(); ents = {e['name']: e for e in w.code_entries()}
code = lambda n: [(int(a, 16), i) for a, i in (l.split(': ', 1) for l in w.disasm(ents[n], refs) if re.match(r'[0-9a-f]+: ', l))]
rus = sys.argv[3:] == ['rus']
# the English names
names = {}
for e in ents.values():
    ls = [i for _, i in code(e['name'])] if e['name'].startswith('gml_Script') else []
    got = {n.group(1): ast.literal_eval(m.group(1)) for a, b in zip(ls, ls[1:]) if (m := re.match(r"push\.s (.*)$", a)) and (n := re.match(r'pop\.v\.s global\.(\w+_str)$', b))}
    if got.get('badtouch_str') == 'Bad Touch' and got.get('sweetdrinks_str') == 'Sweet Drinks':
        names = got; break
assert names or rus, 'no English names found'
key = lambda name: name.lower().replace(' ', '') + '_str'          # Bad Touch -> badtouch_str: how the game names its texts
# the drinks each list draws, top to bottom; and the page each of the six places opens
shown, mode = {}, None
for a, i in code('gml_Object_textx_Draw_0'):
    if a < 0x1338 and not rus: continue                                  # the headings and buttons come first
    if m := re.match(r"push\.s '(\w+)'$", i): mode = m.group(1)
    elif m := re.search(r'global\.(\w+_str)$', i): shown.setdefault(mode, []).append(m.group(1) if rus else names[m.group(1)])
pages = {}
for slot in range(1, 7):
    mode = None; ls = [i for _, i in code('gml_Object_ba%d_Mouse_7' % slot)]
    test = None; got = {}
    for x, y in zip(ls, ls[1:]):
        if m := re.match(r"push\.s '(\w+)'$", x):
            if y.startswith('cmp') and '==' in y: test = m.group(1)
        if y == 'pop.v.i global.recipeindex': got.setdefault(test, []).append(int(re.match(r'pushi (\d+)', x).group(1)))
    for t in got:                                            # the translated game asks for English first, for Russian last
        pages.setdefault(t, []).extend(got[t][-1:] if rus else got[t])
ours, checks, bad = {}, 0, 0
for l in subprocess.run([sys.argv[2], 'dump'] + ['rus'] * rus, capture_output=True, text=True, check=True).stdout.splitlines():
    t, group, *rows = l.split('\t'); mode = group.lower().split()[0]; ours[mode] = rows
    if t != '0' and not rus: checks += 1; bad += group != names[mode + 'drinks_str']
    if rus:                                                  # the same pages, place by place, and the names in that order among all that are drawn
        checks += 1; n = len(rows); drawn = iter(shown.get(mode, []))
        if [int(r.split('=')[0]) for r in rows] != pages.get(mode, [])[:n] or not all(key(r.split('=')[1]) in drawn for r in rows): bad += 1; print('MISMATCH', group, rows)
        continue
    want = ['%d=%s' % p for p in zip(pages.get(mode, []), shown.get(mode, []))]
    checks += 1
    if rows != want or len(pages[mode]) != len(shown[mode]): bad += 1; print('MISMATCH', group, rows, 'game:', want)
checks += 1; bad += not set(ours) <= set(shown)
print('recipe book: %d checks against the game, %d mismatches' % (checks, bad))
sys.exit(bad != 0)
