#!/usr/bin/env python3
"""Verify source/story.c + story.tsv against the game's own dayNcontrol/mixNcontrol bytecode.
  storyvm.py data.win story_cli story.tsv [trials]"""
import sys, os, re, random, subprocess, collections
sys.path.insert(0, os.path.dirname(__file__))
from gmvm import execute, load_prog, Sym
from gmwin import WinFile
from story import string_tables

win, cli, tsv = sys.argv[1:4]
trials = int(sys.argv[4]) if len(sys.argv) > 4 else 4000
w = WinFile(win); refs = w.build_refs()
ents = {e['name']: e for e in w.code_entries()}
text = lambda n: w.disasm(ents['gml_' + n], refs)
files, _ = string_tables(w, text)
rows = [l.rstrip('\n').split('\t') for l in open(tsv)][1:]
groups = collections.defaultdict(list)
for r in rows:
    if r[0] in ('day', 'mix') and not r[9].startswith('brk=1'):    # breaks and jukebox rows are exercised by tests/test_days.c
        groups[(r[0], int(r[1]), int(r[2]), int(r[3]))].append(r)
progs = {}
rnd = random.Random(11)
keys = sorted(groups)
cases, queries = [], []
for _ in range(trials):
    k = rnd.choice(keys)
    vals = collections.defaultdict(set)
    for r in groups[k]:
        for t in filter(None, r[4].split(',')):
            m = re.match(r'(\w+)(==|!=|>=|<=|<|>)(.*)$', t)
            if m and not t.startswith('?'):
                if m.group(3).startswith('@'): vals[m.group(3)[1:]]; vals[m.group(1)]
                else: vals[m.group(1)].add(m.group(3))
    ctx = {}
    for var, vs in vals.items():
        numeric = all(re.match(r'-?\d+$', v) for v in vs)     # keep values type-consistent with the variable
        pool = list(vs) + (['0', '1', '99'] if numeric else ['zz'])
        if not vs: pool = ['beer', 'zz', 'srush']   # only compared against another variable
        ctx[var] = rnd.choice(pool)
    cases.append((k, ctx))
    queries.append('%s %d %d %d %s' % (k[0], k[1], k[2], k[3], ' '.join('%s=%s' % kv for kv in ctx.items())))
out = subprocess.run([cli, tsv], input='\n'.join(queries) + '\n', capture_output=True, text=True, check=True).stdout.split('\n')
bad = exact = 0
for (k, ctx), got in zip(cases, out):
    name = 'gml_Script_%s%dcontrol' % (k[0], k[1])
    if k[1] < 0: name = 'gml_Script_%s%dcontrol' % ('prologue' if k[0] == 'day' else 'promix', -1 - k[1])
    if name not in progs: progs[name] = load_prog(w, refs, name)
    init = {'cur_client': k[2], 'cur_stage': k[3]}
    for var, v in ctx.items(): init[var] = int(v) if re.match(r'-?\d+$', v) else v
    outcomes = set()
    for conds, fx in execute(progs[name], init):
        tb = [f for f in fx if f[0] == 'call' and f[1] == 'textbox_create']
        if tb:
            a = tb[-1][2]; outcomes.add('%s %s' % (files.get(str(a[0]).replace('global.', ''), str(a[0])), a[1]))
        elif fx and any(f[1] == 'mixertips' for f in fx if f[0] == 'call'): outcomes.add(' 0')
        elif k[0] == 'day' and {f[1] for f in fx if f[0] == 'set'} & {'global.cur_client', 'global.cur_stage'} and not any(f[1] == 'global.cur_day' for f in fx if f[0] == 'set'): outcomes.add(' 0')      # on to the next guest, without a word
    ok = (got in outcomes) or (got == 'none' and not outcomes)
    if len(outcomes) == 1 and ok and got in outcomes: exact += 1
    if not ok:
        bad += 1
        if bad <= 5: print('MISMATCH', k, ctx, 'C:', got, 'game:', sorted(outcomes))
print('trials %d | single-outcome agreements %d | mismatches %d' % (trials, exact, bad))
sys.exit(1 if bad else 0)
