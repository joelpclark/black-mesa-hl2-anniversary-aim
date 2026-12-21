"""Dump a Steam Input layout VDF: per action set, each physical input -> mode, settings, bindings."""
import re, sys

def tokens(s):
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|([{}])', s):
        yield m.group(1) if m.group(1) is not None else m.group(2)

def parse(s):
    it = tokens(s)
    def obj():
        d = []
        for t in it:
            if t == '}':
                return d
            v = next(it)
            d.append((t, obj() if v == '{' else v))
        return d
    return obj()

def get(d, k):
    return [v for kk, v in d if kk == k]

def first(d, k, default=None):
    r = get(d, k)
    return r[0] if r else default

root = parse(open(sys.argv[1], encoding='utf-8', errors='replace').read())
cm = first(root, 'controller_mappings')
print('title:', first(cm, 'title'), '| type:', first(cm, 'controller_type'))
groups = {}
for g in get(cm, 'group'):
    groups[first(g, 'id')] = g

def describe(g):
    mode = first(g, 'mode')
    out = [f'mode={mode}']
    settings = first(g, 'settings') or []
    if settings:
        out.append('settings{' + ', '.join(f'{k}={v}' for k, v in settings) + '}')
    ga = first(g, 'gameactions') or []
    if ga:
        out.append('ANALOG->' + ', '.join(f'{k}:{v}' for k, v in ga))
    lines = [' '.join(out)]
    inputs = first(g, 'inputs') or []
    for iname, ival in inputs:
        for act_name, act in ival:  # activators
            for atype, a in act:
                binds = first(a, 'bindings') or []
                bl = [v for k, v in binds if k == 'binding']
                st = first(a, 'settings') or []
                sts = (' {' + ', '.join(f'{k}={v}' for k, v in st) + '}') if st else ''
                lines.append(f'      {iname:<16} {atype:<12} {" | ".join(bl)}{sts}')
    return lines

for p in get(cm, 'preset'):
    print(f'\n=== action set: {first(p, "name")} ===')
    gsb = first(p, 'group_source_bindings') or []
    for gid, src in gsb:
        if 'inactive' in src:
            continue
        g = groups.get(gid)
        if not g:
            continue
        d = describe(g)
        print(f'  [{src}] ' + d[0])
        for l in d[1:]:
            print(l)
