#!/usr/bin/env python3
"""Compare source/endings.c and the wrong-drink count in bar.c with the game's own code.
  endingsvm.py data.win test_endings [trials]"""
import sys, os, random, subprocess
sys.path.insert(0, os.path.dirname(__file__))
from gmvm import execute, load_prog
from gmwin import WinFile

w = WinFile(sys.argv[1]); refs = w.build_refs(); cli = sys.argv[2]
trials = int(sys.argv[3]) if len(sys.argv) > 3 else 1500
P = {n: load_prog(w, refs, 'gml_' + n) for n in ('Object_ending_tester_Create_0', 'Script_endings_control', 'Script_dategetto', 'Script_gameover_mix', 'Script_drinkqueue_add', 'Script_drink_a', 'Script_drink_b')}
def one(name, init):
    paths = execute(P[name], init)
    fxs = [fx for _c, fx in paths]
    assert fxs and all(str(f) == str(fxs[0]) for f in fxs), (name, init, len(paths))
    return fxs[0]
def sets(fx): return {f[1][7:]: f[2] for f in fx if f[0] == 'set' and f[1].startswith('global.')}
def calls(fx, name): return [f[2] for f in fx if f[0] == 'call' and f[1] == name]

VAL = {'seidrunk1': ['drunk', 'early', 'sober'], 'sei5': ['good', 'bad'], 'sei6': ['good', 'almost', 'bad'], 'stel1': ['right', 'wrong'], 'stel2': ['right', 'wrong'],
       'stel4': ['right', 'wrong'], 'stel5': ['right', 'wrong'], 'miki1': ['tea', 'bitter', 'girlter', 'other'], 'miki5': ['tea', 'good', 'bad'], 'truevirgilio2': ['right', 'wrong'], 'almadrunk2': [0, 1], 'alma7': ['btini', 'alcohol', 'sweet', 'other'],
       'dorodrink1': ['pwman', 'pman', 'srush', 'other'], 'dorodrink7': ['woman', 'rush', 'lrush', 'other'], 'dorodrink9': ['pwo', 'right', 'ssrush', 'girlysweet', 'alcohol', 'other']}
NEXT = {1: 5, 2: 7, 3: 11, 4: 9, 5: 13, 6: 13}
rnd = random.Random(5)
asks, want = [], []
for _ in range(trials):
    lucky = rnd.random()                       # often the right answers, or the longer routes would hardly come up
    flags = {}
    for k, v in VAL.items():
        good = v[1] if k == 'seidrunk1' else v[0]
        flags[k] = good if rnd.random() < lucky else rnd.choice(v)
    rent = rnd.random() < 0.9
    g = dict(badend=0, concertend=0, curryend=0, almaend=0, doroend=0, housedl=1 if rent else 2, cur_day=20, **flags)
    g.update({k: v for k, v in sets(one('Object_ending_tester_Create_0', g)).items() if k.endswith('end')})
    stage, seq = 1, []
    for _guard in range(40):
        if stage >= 13: break
        g['cur_stage'] = stage
        tb = {str(calls(fx, 'textbox_create')[0][1]) for _c, fx in execute(P['Script_endings_control'], dict(g)) if calls(fx, 'textbox_create')}
        nx = {sets(fx)['cur_stage'] for _c, fx in execute(P['Script_endings_control'], dict(g)) if 'cur_stage' in sets(fx)}
        if tb: assert len(tb) == 1; seq.append(int(tb.pop())); stage = NEXT[seq[-1]]
        elif nx: assert len(nx) == 1; stage = nx.pop()
        else: stage = sets(one('Script_dategetto', dict(g)))['cur_stage']         # the date card moves it on
    asks.append('E,%d %s' % (rent, ' '.join('%s=%s' % kv for kv in flags.items()))); want.append(' '.join(map(str, seq)))
for d in range(1, 20):
    for c in range(1, 8):
        for s in range(1, 20):
            asks.append('G,%d,%d,%d' % (d, c, s))
            want.append(str(calls(one('Script_gameover_mix', dict(cur_day=d, cur_client=c, cur_stage=s)), 'textbox_create_alt')[0][1]))
for i in ('rum abs tea fed fwater srush sstar bfairy scloud beer fmoai fdream moblast gpunch pdriver splex mablast cspike bjane btouch btini cvelvet fweaver mblast gtemple blight zstar pman pwman').split():
    asks.append('Q,' + i)
    q = execute(P['Script_drinkqueue_add'], dict(shouldpay=1, rightdrink=0, rightdrink1=0, rightdrink2=0, slotamount=1, bevid_a=i, bevid_b=''))
    n = {len(calls(fx, 'ds_list_insert')) for _c, fx in q}
    assert len(n) == 1; want.append(str(n.pop()))
moai = 0
for sl in 'ab':
    mix = dict(mixed=1, **{k: v for q in 'ab' for k, v in (('mod_a' + q, 1), ('mod_b' + q, 1), ('mod_c' + q, 2), ('mod_d' + q, 3), ('mod_e' + q, 5), ('mixed_' + q, 1), ('age_' + q, 0), ('otr_' + q, 0), ('failed_' + q, 0))}, age=0, otr=0, failed=0)
    for d in range(1, 20):
        for c in (1, 2, 3, 5, 10):
            for s in (1, 2, 7, 8, 19, 20):
                r = {''.join(str(int('ft_' + k in x)) for k in ('any', 'alma', 'stella')) for x in (sets(fx) for _c, fx in execute(P['Script_drink_' + sl], dict(mix, cur_day=d, cur_client=c, cur_stage=s))) if x.get('bevid_' + sl) == 'fmoai'}
                assert len(r) == 1, (sl, d, c, s, r)
                asks.append('M,%s,%d,%d,%d' % (sl, d, c, s)); want.append(r.pop()); moai += want[-1] != '100'
assert moai > 20
got = [l.strip() for l in subprocess.run([cli, 'cli'], input='\n'.join(asks) + '\n', capture_output=True, text=True, check=True).stdout.split('\n')][:len(asks)]
bad = [(a, x, y) for a, x, y in zip(asks, want, got) if x != y]
for a, x, y in bad[:5]: print('MISMATCH', a, 'game:', x, 'port:', y)
print('endings and game over against the game: %d checks, %d different routes, mismatches %d' % (len(asks), len(set(want[:trials])), len(bad)))
sys.exit(1 if bad or len(got) != len(asks) else 0)
