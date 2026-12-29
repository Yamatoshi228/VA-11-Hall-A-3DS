#!/usr/bin/env python3
"""Reference check: run the game's own drink_a bytecode on a shaker state.
Used to verify the extracted rule table (source/mixer.c) against the original logic."""
import re, sys, random, subprocess, os
sys.path.insert(0, os.path.dirname(__file__))
from gmwin import WinFile

def load(win):
    w = WinFile(win); refs = w.build_refs()
    e = next(x for x in w.code_entries() if x['name'] == 'gml_Script_drink_a')
    prog = []
    for l in w.disasm(e, refs):
        addr, ins = l.split(': ', 1)
        prog.append((int(addr, 16), ins))
    return prog

def run(prog, g):
    idx = {a: i for i, (a, _) in enumerate(prog)}
    g = dict(g); st = []; pc = 0
    def val(x): return x
    while pc < len(prog):
        a, ins = prog[pc]; pc += 1
        op = ins.split()[0].split('.')[0]; full = ins
        if op == 'exit': break
        elif op in ('pushglb', 'push', 'pushloc'):
            m = re.match(r'\w+\.v (\S+)', full)
            if m: st.append(g.get(m.group(1).split('.', 1)[1], 0)); continue
            m = re.match(r"push\.s '(.*)'$", full)
            if m: st.append(m.group(1)); continue
            m = re.match(r'push\.[ie] (-?\d+)', full)
            st.append(int(m.group(1)))
        elif op == 'pushi': st.append(int(full.split()[1]))
        elif op == 'conv':
            t = full.split()[0].split('.')[2]
            if t == 'b': st.append(1 if st.pop() not in (0, '', False) else 0)
            elif t == 'd': st.append(float(st.pop()))
        elif op == 'not': st.append(0 if st.pop() else 1)
        elif op == 'cmp':
            m = re.match(r'cmp\.\w\.\w (\S+)', full); k = m.group(1)
            b, a2 = st.pop(), st.pop()
            st.append(int({'==': a2 == b, '!=': a2 != b, '>=': a2 >= b, '<=': a2 <= b, '<': a2 < b, '>': a2 > b}[k]))
        elif op in ('bf', 'bt', 'b'):
            tgt = int(full.split()[1][1:], 16)
            c = None if op == 'b' else st.pop()
            if op == 'b' or (op == 'bf' and not c) or (op == 'bt' and c): pc = idx[tgt]
        elif op == 'pop':
            m = re.match(r'pop\.\w\.\w (\S+)', full)
            v = st.pop()
            if m and m.group(1).startswith('global.'): g[m.group(1)[7:]] = v
        elif op == 'call':
            m = re.match(r'call (\w+)\((\d+)\)', full)
            n = int(m.group(2)); args = [st.pop() for _ in range(n)]
            st.append(args[-1] if m.group(1) == 'choose' else 0)
        elif op == 'popz': st.pop()
        else: raise SystemExit('unsupported: ' + full)
    return g.get('bevid_a', '')

def random_state(r):
    n = r.choice([0, 1, 2, 3, 4, 5])
    left = 20; mods = []
    for _ in range(5):
        v = r.randint(0, min(left, 6)); mods.append(v); left -= v
    r.shuffle(mods)
    return dict(zip(('mod_aa', 'mod_ba', 'mod_ca', 'mod_da', 'mod_ea'), mods))

if __name__ == '__main__':
    win, mixer = sys.argv[1], sys.argv[2]
    prog = load(win)
    r = random.Random(7)
    states = []
    # include every recipe's exact amounts so rules actually fire
    for _ in range(60000):
        s = random_state(r)
        s.update(age_a=r.randint(0, 1), otr_a=r.randint(0, 1), mixed_a=r.randint(0, 1), failed_a=r.choice([0, 0, 0, 1]),
                 exdrink_a='', cur_day=0, cur_client=0, cur_stage=0)
        states.append(s)
    # states that satisfy each extracted rule exactly, plus single-flag perturbations
    keys = ('mod_aa', 'mod_ba', 'mod_ca', 'mod_da', 'mod_ea', 'age_a', 'otr_a', 'mixed_a', 'failed_a')
    for line in list(open(sys.argv[3] if len(sys.argv) > 3 else 'build_data/romfs/drinks.tsv'))[1:]:
        c = line.rstrip('\n').split('\t')[7]
        if not c: continue
        base = dict(mod_aa=0, mod_ba=0, mod_ca=0, mod_da=0, mod_ea=0, age_a=0, otr_a=0, mixed_a=1, failed_a=0,
                    exdrink_a='', cur_day=0, cur_client=0, cur_stage=0)
        for t in c.split(','):
            m = re.match(r'(\w+?)(==|!=|>=)(-?\d+)$', t)
            k = m.group(1) + ('' if m.group(1).startswith('mod_') else '_a'); v = int(m.group(3))
            base[k] = v if m.group(2) != '!=' else 1
        states.append(dict(base))
        for k in keys:
            for dv in (1, -1):
                s2 = dict(base); s2[k] = max(0, s2[k] + dv); states.append(s2)
    ref = [run(prog, dict(s)) for s in states]
    inp = '\n'.join('%d %d %d %d %d %d %d %d %d' % (s['mod_aa'], s['mod_ba'], s['mod_ca'], s['mod_da'], s['mod_ea'],
                    s['age_a'], s['otr_a'], s['mixed_a'], s['failed_a']) for s in states) + '\n'
    out = subprocess.run([mixer], input=inp, capture_output=True, text=True, check=True).stdout.split('\n')
    bad = [(s, a, b) for s, a, b in zip(states, ref, out) if a != b]
    hit = sum(1 for a in ref if a not in ('failed', ''))
    print('states %d, matched a recipe in the game: %d, mismatches vs C: %d' % (len(states), hit, len(bad)))
    for s, a, b in bad[:5]: print(s, 'game:', a, 'c:', b)
    sys.exit(1 if bad else 0)
