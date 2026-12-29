#!/usr/bin/env python3
"""Compare what the bar's TV shows on every channel and day with the game's own code.
  tvvm.py data.win tv_cli"""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))
from gmvm import execute, load_prog
from gmwin import WinFile
win, cli = sys.argv[1:3]
w = WinFile(win); refs = w.build_refs()
objs, sprs = w.ptr_list('OBJT'), w.names('SPRT')
prog = load_prog(w, refs, 'gml_Object_bg_tv_Step_0')
names = w.names('OBJT')
def picture(o):
    k = w.i32(objs[o] + 4)
    if k >= 0: return sprs[k]
    for _c, fx in execute(load_prog(w, refs, 'gml_Object_%s_Draw_0' % names[o]), {}):      # no picture of its own: its drawing code names it
        for f in fx:
            if f[0] == 'call' and f[1] == 'draw_sprite_ext': return sprs[f[2][0]]
checks = bad = 0
for line in subprocess.run([cli, 'table'], capture_output=True, text=True, check=True).stdout.split('\n'):
    if not line: continue
    ch, day, mine = line.split(); made = set()
    for conds, fx in execute(prog, dict(cur_channel=int(ch), cur_day=int(day), can_anna=0, can_change=0, click=0, annainterferance=-5)):
        made |= {a[2] for f in fx if f[0] == 'call' and f[1] == 'instance_create' for a in [f[2]]}
    want = {picture(o) for o in made}
    checks += 1
    if want != {mine}: bad += 1; print('MISMATCH channel', ch, 'day', day, want, mine)
print('TV: %d channels and days checked, %d mismatches' % (checks, bad))
sys.exit(bad != 0)
