#!/usr/bin/env python3
"""Tiny symbolic executor for GML bytecode (enough for the game's dayNcontrol scripts).

Concrete globals are given; anything unknown is a Sym. Comparisons/branches on Syms fork the
path and record a path condition. Calls and global writes are recorded as effects."""
import re, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from gmwin import WinFile

class Sym(str):
    """Symbolic value, named by its source (e.g. 'global.ch1')."""

def concrete(v): return not isinstance(v, Sym)

def _consts(conds, name):
    """What the path conditions already tell us about variable `name`: (equal-to or None, not-equal set)."""
    eq, ne = None, set()
    for text, truth in conds:
        m = re.match(r'^(\S+) (==|!=) (\S+)$', text)
        if not m or m.group(1) != name or m.group(3).startswith(('global.', 'self.')):
            continue
        is_eq = (m.group(2) == '==') == truth
        try: c = int(m.group(3))
        except ValueError: c = m.group(3)
        if is_eq: eq = c
        else: ne.add(c)
    return eq, ne

def load_prog(w, refs, name):
    e = next(x for x in w.code_entries() if x['name'] == name)
    prog = []
    for l in w.disasm(e, refs):
        a, ins = l.split(': ', 1)
        prog.append((int(a, 16), ins))
    return prog

def execute(prog, init, max_paths=4000):
    idx = {a: i for i, (a, _) in enumerate(prog)}
    out, work = [], [(0, [], dict(init), [], [])]
    n = 0
    while work and n < max_paths:
        pc, st, g, conds, fx = work.pop()
        n += 1
        steps = 0
        while pc < len(prog) and steps < 5000:
            steps += 1
            a, ins = prog[pc]; pc += 1
            op = ins.split()[0].split('.')[0]
            if op in ('exit', 'ret'):
                if op == 'ret' and st: fx.append(('ret', st[-1]))      # a script's return value
                break
            elif op in ('pushglb', 'push', 'pushloc', 'pushbltn'):
                m = re.match(r"""\w+\.s (?:'(.*)'|"(.*)")$""", ins, re.S)
                if m: st.append(m.group(1) if m.group(1) is not None else m.group(2)); continue
                m = re.match(r'\w+\.[ie] (-?\d+)$', ins)
                if m: st.append(int(m.group(1))); continue
                m = re.match(r'\w+\.[df] (\S+)$', ins)
                if m: st.append(float(m.group(1))); continue
                m = re.match(r'\w+\.[bl] (-?\d+)$', ins)
                if m: st.append(int(m.group(1))); continue
                m = re.match(r'\w+\.v (\S+)', ins)
                nm = m.group(1)
                if nm.startswith('global.') and nm[7:] in g: st.append(g[nm[7:]])
                elif nm.startswith('self.') and nm[5:] in g: st.append(g[nm[5:]])
                else: st.append(Sym(nm))
            elif op == 'pushi': st.append(int(ins.split()[1]))
            elif op == 'dup': st.append(st[-1])
            elif op == 'popz': st.pop()
            elif op == 'conv':
                t = ins.split()[0].split('.')[2]
                v = st.pop()
                if t == 'b' and concrete(v): v = 1 if v not in (0, '', 0.0) else 0
                st.append(v)
            elif op == 'not':
                v = st.pop(); st.append((0 if v else 1) if concrete(v) else Sym('!' + v))
            elif op in ('add', 'sub', 'mul', 'div', 'and', 'or', 'xor'):
                b, a2 = st.pop(), st.pop()
                if concrete(a2) and concrete(b) and not isinstance(a2, str) and not isinstance(b, str):
                    f = {'add': lambda x, y: x + y, 'sub': lambda x, y: x - y, 'mul': lambda x, y: x * y,
                         'div': lambda x, y: x / y if y else 0, 'and': lambda x, y: int(x) & int(y),
                         'or': lambda x, y: int(x) | int(y), 'xor': lambda x, y: int(x) ^ int(y)}[op]
                    st.append(f(a2, b))
                else: st.append(Sym('(%s %s %s)' % (a2, op, b)))
            elif op == 'cmp':
                k = re.match(r'cmp\.\w\.\w (\S+)', ins).group(1)
                b, a2 = st.pop(), st.pop()
                if k in ('==', '!='):                   # use what this path already established
                    def known(x, other):
                        if concrete(x) or not x.startswith(('global.', 'self.')): return x, None
                        e, n = _consts(conds, x)
                        return (e if e is not None else x), n
                    a3, na = known(a2, b); b3, nb = known(b, a2)
                    if concrete(a3) and concrete(b3) and (a3 is not a2 or b3 is not b):
                        a2, b = a3, b3
                    elif concrete(b) and na and b in na: st.append(int(k == '!=')); continue
                    elif concrete(a2) and nb and a2 in nb: st.append(int(k == '!=')); continue
                if concrete(a2) and concrete(b):
                    try:
                        st.append(int({'==': a2 == b, '!=': a2 != b, '>=': a2 >= b, '<=': a2 <= b, '<': a2 < b, '>': a2 > b}[k]))
                    except TypeError:       # string vs number: ordering is meaningless, keep it symbolic
                        st.append(Sym('%s %s %s' % (a2, k, b)))
                else: st.append(Sym('%s %s %s' % (a2, k, b)))
            elif op in ('b', 'bt', 'bf'):
                tgt = idx.get(int(ins.split()[1][1:], 16), len(prog))   # a branch past the last instruction ends the script
                if op == 'b': pc = tgt; continue
                c = st.pop()
                if concrete(c):
                    if (op == 'bf' and not c) or (op == 'bt' and c): pc = tgt
                else:
                    key = str(c)
                    known = None                          # same condition already decided on this path?
                    for t, v in conds:
                        if t == key: known = v
                        elif t == '!' + key: known = not v
                        elif key == '!' + t: known = not v
                    if known is not None:
                        if (op == 'bf' and not known) or (op == 'bt' and known): pc = tgt
                    else:   # fork: branch taken / not taken
                        work.append((tgt, list(st), dict(g), conds + [(key, op == 'bt')], list(fx)))
                        conds = conds + [(key, op != 'bt')]
            elif op == 'pop':
                m = re.match(r'pop\.\w\.\w (\S+)', ins)
                v = st.pop()
                tgt = m.group(1) if m else '?'
                fx.append(('set', tgt, v))
                if tgt.startswith('global.'): g[tgt[7:]] = v
            elif op == 'call':
                m = re.match(r'call (\w+)\((\d+)\)', ins)
                nargs = int(m.group(2)); args = [st.pop() for _ in range(nargs)]   # first arg last pushed
                fx.append(('call', m.group(1), args))
                st.append(Sym('%s()' % m.group(1)))
            elif op in ('pushenv', 'popenv', 'break'): pass
            else: raise SystemExit('unsupported: ' + ins)
        out.append((conds, fx))
    return out

if __name__ == '__main__':
    win, name = sys.argv[1], sys.argv[2]
    w = WinFile(win); refs = w.build_refs()
    prog = load_prog(w, refs, name)
    init = dict(cur_client=int(sys.argv[3]), cur_stage=int(sys.argv[4]))
    for conds, fx in execute(prog, init):
        print('--', conds)
        for f in fx: print('   ', f)
