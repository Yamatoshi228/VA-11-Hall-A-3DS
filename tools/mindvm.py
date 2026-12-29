#!/usr/bin/env python3
"""Compare "can Jill focus today?" and the thoughts shown instead with the game's own code.
  mindvm.py data.win mind_cli story.tsv"""
import os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))
from gmvm import execute, load_prog
from gmwin import WinFile
win, cli, tsv = sys.argv[1:4]
w = WinFile(win); refs = w.build_refs(); ents = {e['name']: e for e in w.code_entries()}
need = dict(l.split() for l in subprocess.run([cli], capture_output=True, text=True, check=True).stdout.split('\n') if l)
prog = load_prog(w, refs, 'gml_Script_distractioncheck')
flags = sorted({r for r in need.values() if r != '-'} | {'shop_tea', 'shop_lamp'})
checks = bad = 0
def focused(day, have):
    got = set()
    for conds, fx in execute(prog, dict({f: int(f in have) for f in flags}, cur_day=day)):
        assert not conds, conds
        got.add(any(f[0] in ('ret', 'return') and str(f[1]) == '1' for f in fx))
    assert len(got) == 1
    return got.pop()
rows = [l.rstrip('\n').split('\t') for l in open(tsv)][1:]
guarded = {int(r[1]) for r in rows if '/' in r[7]}
for day in sorted(guarded):
    for have in [set(), set(flags)] + [{f} for f in flags]:
        n = need[str(day)]; checks += 1
        if focused(day, have) != (n == '-' or n in have): bad += 1; print('MISMATCH day', day, have)
# the guarded hints and their thoughts, counted straight from the scripts
for day in sorted(guarded):
    ls = [l.split(': ', 1)[1] for l in w.disasm(ents['gml_Script_day%dcontrol' % day], refs) if ': ' in l]
    want = set()
    for i, l in enumerate(ls):
        if l.startswith('call distractioncheck'):
            hint = next(re.search(r'odstr\d+$', x).group(0) for x in ls[i:i + 6] if re.search(r'odstr\d+$', x))
            j = next(k for k in range(i, i + 40) if ls[k].startswith('call choose')); n = int(re.search(r'\((\d+)\)', ls[j]).group(1))
            want.add(hint + '/' + ','.join(map(str, sorted(int(re.search(r'distract(\d+)$', x).group(1)) for x in ls[j - n:j]))))
    have = {r[7] for r in rows if r[0] == 'day' and int(r[1]) == day and '/' in r[7]}; checks += 1
    if want != have: bad += 1; print('MISMATCH hints of day', day, sorted(want ^ have))
print('distraction against the game: %d checks on %d days, mismatches %d' % (checks, len(guarded), bad))
sys.exit(1 if bad or len(guarded) != 16 else 0)
