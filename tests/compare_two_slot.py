#!/usr/bin/env python3
"""Checks the two logs written by the two-drink runs: both drinks were mixed and served together once,
and serving them in either slot order leads to the same first dialogue line."""
import sys
def info(path):
    log = open(path).read().split('\n')
    served = None; best = ''; mix = glass = 0
    for l in log:
        if l.startswith('A sfx mixdone'): mix += 1
        if l.startswith('A sfx glassserve'): glass += 1
        if 'Served:' in l and served is None: served = l.split('Served:')[1].split('\n')[0][:60]
        if served and l.startswith('T '):
            p = l.split(' ', 6)
            if len(p) > 6 and p[3] == '0.40' and p[4] == 'ffffffff' and p[5] == '384' and len(p[6]) > len(best): best = p[6]
    return served, mix, glass, best
a, b = info(sys.argv[1]), info(sys.argv[2])
for name, x in (('normal', a), ('swapped', b)):
    assert x[0] and ' + ' in x[0], '%s: no two-drink serve (%r)' % (name, x[0])
    assert x[1] == 4 and x[2] == 1, '%s: expected 2 shakes, each with its two sounds, and 1 serve, got %d and %d' % (name, x[1], x[2])
    assert len(x[3]) > 5, '%s: no scene started' % name
assert a[3] == b[3], 'slot order changed the scene: %r vs %r' % (a[3], b[3])
print('two drinks in two slots OK (same scene either way; "%s" / "%s")' % (a[0].strip(), b[0].strip()))
