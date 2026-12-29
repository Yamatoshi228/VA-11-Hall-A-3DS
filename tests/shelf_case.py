#!/usr/bin/env python3
"""An order on a day from the save: takes the first bottle off the recipe book's shelf and serves it.
  shelf_case.py <romfs> <save_dir> <day> <right|wrong>   -> writes slot01.sav, prints the host_sim arguments"""
import os, sys
rom, save, day, stella = sys.argv[1:5]
rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(rom, 'story.tsv'), encoding='utf-8')][1:]
r = next(r for r in rows if r[0] == 'mix' and r[1] == day)
os.makedirs(save, exist_ok=True)
with open(os.path.join(save, 'slot01.sav'), 'w', newline='\n') as f:
    f.write('VA11DS-SAVE 1\nwhen=1700000000\nday=%s\nclient=%s\nstage=%s\nphase=1\npointer=0\ndrunk=-1\ntips=0\nserved=0\nstage_set=0\nvolume=256\nctx.stel1=right\nctx.stel2=%s\nend\n' % (r[1], r[2], r[3], stella))
print('RIGHT@3 A@5 A@8 L@20 A@30 A@40')            # load; the last tab; take the bottle; serve it
