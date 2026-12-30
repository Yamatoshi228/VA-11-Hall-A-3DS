#!/usr/bin/env python3
"""Export the bar's story logic from the game's dayNcontrol / mixNcontrol scripts.

dayNcontrol  : (client, stage) -> which dialogue scene to start, order hint, drunk level
mixNcontrol  : (client, stage) + the drink that was served -> reaction scene, flags, tips
Written as TSV rows, one per execution path (conditions are an AND of simple terms)."""
import ast, os, re, sys, collections
sys.path.insert(0, os.path.dirname(__file__))
from gmvm import execute, load_prog, Sym
from gmwin import WinFile

TERM = re.compile(r'^(?:global|self)\.(\w+) (==|!=|>=|<=|<|>) (.+)$')

def norm_cond(text, truth):
    """('global.bevid_a == srush', True) -> 'bevid_a==srush'; False flips the operator."""
    flip = {'==': '!=', '!=': '==', '>=': '<', '<=': '>', '<': '>=', '>': '<='}
    if 'global.mod_aa add' in text and text.rstrip(')').endswith('== 17'):      # Virgilio's order: exactly 17 units in the shaker
        return 'total_a%s17' % ('==' if truth != text.startswith('!') else '!=')
    neg = text.startswith('!')
    t = text[1:] if neg else text
    truth = truth != neg
    m = TERM.match(t)
    if m:
        v, op, val = m.groups()
        return '%s%s%s' % (v, op if truth else flip[op], val.replace('global.', '@'))
    m = re.match(r'^(?:global|self)\.(\w+)$', t)
    if m:
        return '%s%s0' % (m.group(1), '!=' if truth else '==')
    return '?(%s)=%s' % (t, int(truth))          # not evaluable offline (instance_exists, choose, ...)

def simplify(terms):
    """Drop redundant terms: `x!=a` is implied by `x==b`; exact duplicates; keep order."""
    eq = {re.match(r'(\w+)==', t).group(1) for t in terms if re.match(r'\w+==[^=@]', t)}   # constant equalities only
    out = []
    for t in terms:
        m = re.match(r'(\w+)!=[^@]', t)               # var!=@other is NOT implied by a constant equality
        if m and m.group(1) in eq: continue
        if t not in out: out.append(t)
    return out

def settle(terms):
    """Answer what the app has no live value for: no Steam achievement is held.  distractioncheck() is answered "she can
    focus"; the thoughts shown when she cannot are added to the order hint by order_spec().  None if the path cannot happen."""
    known = {'?(distractioncheck())': '1', '?(steam_get_achievement())': '0'}
    out = []
    for t in terms:
        head, _, val = t.rpartition('=')
        if head in known:
            if known[head] != val: return None
            continue
        out.append(t)
    return out

def thought_pool(prog_text):
    """The random thoughts a script shows when Jill is distracted: the arguments of its choose(...) calls, "1,2,3"."""
    ls = [l.split(': ', 1)[1] for l in prog_text if ': ' in l]
    pools = set()
    for i, l in enumerate(ls):
        m = re.match(r'call choose\((\d+)\)', l)
        if not m: continue
        nums = [re.search(r'global\.distract(\d+)$', a) for a in ls[max(0, i - int(m.group(1))):i]]
        if nums and all(nums): pools.add(','.join(str(n) for n in sorted(int(n.group(1)) for n in nums)))
    assert len(pools) <= 1, pools
    return pools.pop() if pools else ''

def order_spec(order, conds, pool):
    """odstr69 -> "odstr69/1,2,3" when the game shows it only while Jill can focus, and one of these thoughts otherwise."""
    if order and any('distractioncheck' in t for t, _ in conds):
        assert pool, order
        return order + '/' + pool
    return order

def feasible(terms):
    """False if a path asks for the same variable to equal two constants, or == and != the same one."""
    eq, ne = {}, {}
    for t in terms:
        m = re.match(r'(\w+)(==|!=)([^@].*)$', t)
        if not m: continue
        v, op, c = m.groups()
        if op == '==':
            if eq.setdefault(v, c) != c or c in ne.get(v, ()): return False
        else:
            if eq.get(v) == c: return False
            ne.setdefault(v, set()).add(c)
    for t in terms:                                   # var-vs-var terms are decidable once both are pinned
        m = re.match(r'(\w+)(==|!=)@(\w+)$', t)
        if m and m.group(1) in eq and m.group(3) in eq:
            same = eq[m.group(1)] == eq[m.group(3)]
            if (m.group(2) == '==') != same: return False
    return True

def string_tables(w, text, tl='en'):
    """chN / tuto globals -> English script names; odstrN -> English order hints."""
    files = {}
    lines = [l.split(': ', 1)[1] for l in text('Object_strings_controller_Create_0')]
    for a, b in zip(lines, lines[1:]):
        m, n = re.match(r"push\.s (.*)$", a), re.match(r'pop\.v\.s global\.(\w+)$', b)
        if m and n:
            s = ast.literal_eval(m.group(1))
            if s.startswith('scripts/eng/') and n.group(1) not in files:
                files[n.group(1)] = s[len('scripts/eng/'):-4]
    orders = {}
    # the 1.2 chapters keep their order hints with their own texts
    lines = [l.split(': ', 1)[1] for l in text('Script_order_tl_eng' if tl == 'en' else 'Script_order_tl_' + tl) + text('Script_onepointtwo_' + tl)]
    for a, b in zip(lines, lines[1:]):
        m, n = re.match(r"push\.s (.*)$", a), re.match(r'pop\.v\.s global\.(odstr\d+)$', b)
        if m and n:
            orders[n.group(1)] = ast.literal_eval(m.group(1))
        n = re.match(r'pop\.v\.s global\.(distract\d+)$', b)
        if m and n: orders[n.group(1)] = ast.literal_eval(m.group(1))       # what goes through Jill's head instead
    return files, orders

def main(win, outdir, tl='en'):
    w = WinFile(win); refs = w.build_refs()
    ents = {e['name']: e for e in w.code_entries()}
    text = lambda n: w.disasm(ents['gml_' + n], refs) if 'gml_' + n in ents else []
    files, orders = string_tables(w, text, tl)
    rows, seen = [], set()
    # what "return to the bar" after the mid-shift break does, per day
    back = load_prog(w, refs, 'gml_Script_break_return')
    def break_rows(d):
        out = []
        for conds, fx in execute(back, dict(cur_day=d)):
            sets = ['%s=%s' % (f[1][7:], f[2]) for f in fx if f[0] == 'set' and f[1] in ('global.cur_client', 'global.cur_stage')]
            terms = simplify([norm_cond(t, v) for t, v in conds if 'cur_day' not in t])
            if sets and feasible(terms): out.append((terms, sets))
        return out
    # the three prologue chapters are days -2, -3 and -4 to the game
    controls = [(kind, d, 'gml_Script_%s%dcontrol' % (kind, d)) for kind in ('day', 'mix') for d in range(0, 20)]
    controls += [(kind, -1 - n, 'gml_Script_%s%dcontrol' % (pre, n)) for n in (1, 2, 3) for kind, pre in (('day', 'prologue'), ('mix', 'promix'))]
    if True:
        for kind, d, name in controls:
            if name not in ents: continue
            prog = load_prog(w, refs, name); pool = thought_pool(w.disasm(ents[name], refs))
            for c in range(-2, 16):
                for s in range(-2, 32):
                    paths = execute(prog, dict(cur_client=c, cur_stage=s))
                    # days 8, 12 and 18 (client 3) and 9 (client 5): stage 1 is the call Jill takes in the back room (room 30).  The game goes
                    # there first (out_to_codec), so that scene plays; without it the rest of the shift is skipped.
                    codec = kind == 'day' and (c == 3 or (d, c) == (9, 5)) and s == 1 and any(norm_cond(t, v) == 'room==30' for p, _ in paths for t, v in p)
                    if codec:
                        paths = [([(t, v) for t, v in p if norm_cond(t, v) != 'room==30'], fx) for p, fx in paths
                                 if not any(norm_cond(t, v) == 'room!=30' for t, v in p)]
                    for conds, fx in paths:
                        tb = [f for f in fx if f[0] == 'call' and f[1] == 'textbox_create']
                        if any(f[0] == 'call' and f[1] == 'instance_create' and 307 in f[2] for f in fx):
                            # out_to_break: the second half starts where break_return says
                            for extra, sets in break_rows(d):
                                terms = settle(simplify([norm_cond(t, v) for t, v in conds] + extra))
                                if terms is None: continue
                                row = (kind, d, c, s, ','.join(terms), '', '', '', '', ';'.join(['brk=1'] + sets), '')
                                if feasible(terms) and row not in seen:
                                    seen.add(row); rows.append(row)
                            continue
                        # a guest who does not come today: nothing is said, the shift goes on with the next one
                        moves = {f[1] for f in fx if f[0] == 'set'}
                        skips = kind == 'day' and not tb and 'global.cur_day' not in moves and bool(moves & {'global.cur_client', 'global.cur_stage'})
                        if not fx or not (tb or skips or any(f[1] in ('mixertips', 'mixertips_double') for f in fx if f[0] == 'call')):
                            continue
                        script = ptr = ''
                        if tb:
                            a = tb[-1][2]
                            script = files.get(str(a[0]).replace('global.', ''), str(a[0]))
                            ptr = str(a[1])
                        sets, tips, order, drunk = [], '', '', ''
                        for f in fx:
                            if f[0] == 'set' and f[1].startswith('global.'):
                                v = f[1][7:]
                                if v == 'orders': order = str(f[2]).replace('global.', '')
                                elif v == 'drunklevel_a' and not isinstance(f[2], Sym): drunk = str(f[2])
                                elif v in ('cur_stage', 'cur_client'): sets.append('%s=%s' % (v, f[2]))
                                elif not isinstance(f[2], Sym): sets.append('%s=%s' % (v, f[2]))
                                elif re.match(r'global\.\w+$', f[2]): sets.append('%s=@%s' % (v, f[2][7:]))      # a copy of another value (kim1)
                            elif f[0] == 'call' and f[1] in ('mixertips', 'mixertips_double'):      # four values, or six for two drinks
                                tips = '/'.join(str(x) for x in f[2])
                        terms = settle(simplify([norm_cond(t, v) for t, v in conds]))
                        if terms is None or not feasible(terms):
                            continue
                        cs = ','.join(terms); order = order_spec(order, conds, pool)
                        row = (kind, d, c, s, cs, script, ptr, order, drunk, ';'.join(sets), tips)
                        if row not in seen:
                            seen.add(row); rows.append(row)
    # closing the jukebox moves the shift on (the game's jukebox_advance script)
    prog = load_prog(w, refs, 'gml_Script_jukebox_advance'); pool = thought_pool(text('Script_jukebox_advance'))
    for d in (-4, -3, -2) + tuple(range(1, 20)):
        for c in range(-4, 16):
            for s in range(-4, 32):
                for conds, fx in execute(prog, dict(cur_day=d, cur_client=c, cur_stage=s)):
                    tb = [f for f in fx if f[0] == 'call' and f[1] == 'textbox_create']
                    sets = ['%s=%s' % (f[1][7:], f[2]) for f in fx if f[0] == 'set' and f[1] in ('global.cur_client', 'global.cur_stage')]
                    if not tb and not sets: continue
                    script = ptr = ''
                    if tb:
                        script = files.get(str(tb[-1][2][0]).replace('global.', ''), str(tb[-1][2][0])); ptr = str(tb[-1][2][1])
                    terms = settle(simplify([norm_cond(t, v) for t, v in conds if 'cur_' not in t]))
                    if terms is None: continue
                    order = [str(f[2]).replace('global.', '') for f in fx if f[0] == 'set' and f[1] == 'global.orders']
                    row = ('juke', d, c, s, ','.join(terms), script, ptr, order_spec(order[-1], conds, pool) if order else '', '', ';'.join(sets), '')
                    if feasible(terms) and row not in seen:
                        seen.add(row); rows.append(row)
    os.makedirs(outdir, exist_ok=True)
    with open(os.path.join(outdir, 'story.tsv'), 'w', newline='\n') as f:
        f.write('kind\tday\tclient\tstage\tconds\tscript\tpointer\torders\tdrunk\tsets\ttips\n')
        for r in rows: f.write('\t'.join(map(str, r)) + '\n')
    with open(os.path.join(outdir, 'orders.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for k, v in sorted(orders.items(), key=lambda kv: (kv[0][0] == 'd', int(re.sub(r'\D', '', kv[0])))):
            f.write('%s\t%s\n' % (k, v.replace('\n', ' ').replace('\t', ' ')))
    print('story rows:', len(rows), '| order hints:', len(orders), '| script names:', len(files))
    return rows

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
