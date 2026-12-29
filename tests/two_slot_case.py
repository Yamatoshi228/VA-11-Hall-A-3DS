#!/usr/bin/env python3
"""Builds a two-drink test case from the game's own tables.
  two_slot_case.py <data_dir> <normal|swapped> <save_dir>   -> prints the host_sim arguments, writes slot01.sav
Picks a story row that asks for two specific drinks, saves a mixing moment of that scene (slotamount=2), and
produces the touches that mix the drinks with the recipes from drinks.tsv, in slot order normal or swapped."""
import os, re, sys
data, order, savedir = sys.argv[1], sys.argv[2], sys.argv[3]
rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(data, 'story.tsv'))][1:]
recipes = [l.rstrip('\n').split('\t') for l in open(os.path.join(data, 'drinks.tsv'))][1:]

def recipe(drink_id, size):
    for r in recipes:
        if r[1] == drink_id and r[7] and (not size or r[4] == size):
            return r
    return None

def plan(r):
    """taps needed for a recipe row: amounts per ingredient, ice, age, blend"""
    amt, ice, age, blend = [0] * 5, 0, 0, 0
    for t in r[7].split(','):
        m = re.match(r'(\w+)(==|!=|>=)(-?\d+)$', t)
        if not m: return None
        v, op, n = m.group(1), m.group(2), int(m.group(3))
        if v.startswith('mod_'):
            i = 'abcde'.index(v[4]); amt[i] = max(n, 1) if op == '!=' else n
        elif v == 'otr': ice = 1 if (op == '!=' and n == 0) or (op == '==' and n == 1) else 0
        elif v == 'age': age = 1 if (op == '!=' and n == 0) or (op == '==' and n == 1) else 0
        elif v == 'mixed': blend = 1 if (op == '==' and n == 0) else 0
    return amt, ice, age, blend

chosen = None
for r in rows:
    if r[0] != 'mix' or 'bevid_a==' not in r[4] or 'bevid_b==' not in r[4]: continue
    if '?' in r[4] or '@' in r[4]: continue
    terms = {}
    ok = True
    for t in r[4].split(','):
        if '!=' in t: continue
        k, v = t.split('==')
        terms[k] = v
    if not set(terms) <= {'bevid_a', 'bevid_b', 'drinksize_a', 'drinksize_b'}: continue     # flags / flavors would need more setup
    ra, rb = recipe(terms['bevid_a'], terms.get('drinksize_a')), recipe(terms['bevid_b'], terms.get('drinksize_b'))
    if not ra or not rb: continue
    pa, pb = plan(ra), plan(rb)
    if not pa or not pb or sum(pa[0]) == 0 or sum(pb[0]) == 0: continue
    chosen = (r, ra, rb, pa, pb); break
if not chosen: sys.exit('no suitable two-drink row')
r, ra, rb, pa, pb = chosen
os.makedirs(savedir, exist_ok=True)
with open(os.path.join(savedir, 'slot01.sav'), 'w') as f:
    f.write('VA11DS-SAVE 1\nwhen=1700000000\nday=%s\nclient=%s\nstage=%s\nphase=1\npointer=0\ndrunk=-1\ntips=0\nserved=0\nstage_set=0\nvolume=256\n' % (r[1], r[2], r[3]))
    f.write('ctx.slotamount=2\nend\n')

BTN = [(100, 119), (170, 119), (250, 119), (100, 179), (250, 179)]      # the five ingredient buttons on the bottom screen
ICE, AGE, GO, SLOT1, SLOT2 = (45, 109), (45, 169), (250, 223), (100, 135), (250, 135)
SHAKER = (183, 185)
ev, f = ['RIGHT@3', 'A@5', 'A@8'], 20
def tap(pos):
    global f
    ev.append('T@%d:%d,%d' % (f, pos[0], pos[1])); f += 3
def drag(pos):
    global f
    ev.append('D@%d:%d,%d,%d,%d' % (f, pos[0], pos[1], SHAKER[0], SHAKER[1])); f += 4
def mix_drink(p):
    global f
    amt, ice, age, blend = p
    for i, n in enumerate(amt):
        for _ in range(n): drag(BTN[i])
    if ice: tap(ICE)
    if age: tap(AGE)
    tap(GO)
    f += 320 if blend else 12                                      # a blend needs the shaker to outlast 5 seconds
    tap(GO)                                                        # stop
    tap(GO)                                                        # serve
first, second = (pa, pb) if order == 'normal' else (pb, pa)
mix_drink(first)
mix_drink(second)                                                   # the app moves to the other slot by itself
f += 10
print(' '.join(ev), file=sys.stdout)
print('FRAMES', f + 120, file=sys.stderr)
print('DRINKS %s+%s day %s client %s stage %s' % (ra[1], rb[1], r[1], r[2], r[3]), file=sys.stderr)
