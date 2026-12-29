"""Day 2 without and with the Holo-Plant: thoughts instead of order hints at the mixer, or the hints themselves.
  mind_case.py romfs without.log with.log"""
import sys
rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1] + '/orders.tsv', encoding='utf-8')]
full = lambda t: t.replace('#', '\\n')                       # as the log writes a line break
minds = {full(t) for k, t in rows if k.startswith('distract')} - {'...', '*sigh*'}; hints = {full(t) for k, t in rows if k.startswith('odstr')}
def shown(path):
    text = open(path, encoding='utf-8', errors='replace').read().split('\n'); out = set()
    for l in text:
        if l.startswith('T '):
            t = l.split(' ', 6)[6]
            if t in minds: out.add(('mind', t))
            elif t in hints: out.add(('hint', t))
    return out
a, b = shown(sys.argv[2]), shown(sys.argv[3])
assert a and b, (a, b)
assert {k for k, _ in a} == {'mind'} and {k for k, _ in b} == {'hint'}, (a, b)
print('day 2: without the plant Jill\'s mind wanders, with it the order is shown OK')
