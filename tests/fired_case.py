#!/usr/bin/env python3
"""A paid order that Sugar Rush does not fill, saved with two such mistakes already made.
  fired_case.py <romfs> <save_dir>   -> writes slot01.sav, prints the host_sim arguments"""
import os, sys
rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(sys.argv[1], 'story.tsv'), encoding='utf-8')][1:]
for r in rows:                      # a wrong answer that any other drink gets, from a customer who pays
    if r[0] == 'mix' and int(r[1]) >= 1 and r[10] == '1/0/0/0' and r[4] and all('!=' in t and 'srush' not in t and '?' not in t for t in r[4].split(',')):
        if all(t.split('!=')[0] in ('bevid_a',) for t in r[4].split(',')): break
else: sys.exit('no such order')
os.makedirs(sys.argv[2], exist_ok=True)
with open(os.path.join(sys.argv[2], 'slot01.sav'), 'w', newline='\n') as f:
    f.write('VA11DS-SAVE 1\nwhen=1700000000\nday=%s\nclient=%s\nstage=%s\nphase=1\npointer=0\ndrunk=-1\ntips=0\nfails=2\nserved=0\nstage_set=0\nvolume=256\nend\n' % (r[1], r[2], r[3]))
ev, f = ['RIGHT@3', 'A@5', 'A@8'], 20
for x, y, n in ((100, 119, 2), (250, 119, 1)):              # Sugar Rush: 2 Adelhyde, 1 Powdered Delta, mixed
    for _ in range(n):
        ev.append('D@%d:%d,%d,183,185' % (f, x, y)); f += 4
for _ in range(3):                                          # Go, Stop, Serve
    ev.append('T@%d:250,223' % f); f += 15
ev += ['A@%d' % k for k in range(f + 10, 240, 4)]      # the title is back by then
print(' '.join(ev))
