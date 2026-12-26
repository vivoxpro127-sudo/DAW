#!/usr/bin/env python3
"""Compares the free descriptions of Windows' interfaces with Microsoft's own: same methods, same order, same identifiers?
Wine shares its descriptions with the free ones, so a mistake in them would never show up in Wine.
Use: compare-headers.py folder-of-Microsoft-headers free-folder [free-folder ...] -- names-file (one interface per line)"""
import pathlib, re, sys
cut = sys.argv.index('--'); real, free, wanted = pathlib.Path(sys.argv[1]), [pathlib.Path(p) for p in sys.argv[2:cut]], pathlib.Path(sys.argv[cut + 1]).read_text().split()

def clean(t): return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', t, flags=re.S))
def count(args):
    args = re.sub(r'__?[A-Za-z_]*(?:opt|bytecount|ecount|reads|writes|In|Out|Outptr|COM)[A-Za-z_]*_?\s*\([^()]*(?:\([^()]*\)[^()]*)*\)', '', args); args = args.strip()
    if args in ('', 'void', 'VOID'): return 0
    depth, n = 0, 1
    for c in args: depth += c in '(<'; depth -= c in ')>'; n += c == ',' and depth == 0
    return n
def body(t, at):
    i = t.index('{', at); d = 0
    for j in range(i, len(t)):
        d += t[j] == '{'; d -= t[j] == '}'
        if d == 0: return t[i + 1:j]
def methods(b):
    b = re.sub(r'#if defined\(_MSC_VER\).*?#else(.*?)#endif', r'\1', b, flags=re.S)       # the free ones hold two orders; ours is the second
    b = re.sub(r'#ifndef WIDL_EXPLICIT_AGGREGATE_RETURNS(.*?)#else.*?#endif', r'\1', b, flags=re.S); b = re.sub(r'#if.*?\n|#e.*?\n', '\n', b); out = []
    for m in re.finditer(r'STDMETHOD_\s*\([^;]*?,\s*(\w+)\s*\)\s*\(|STDMETHOD\s*\(\s*(\w+)\s*\)\s*\(|virtual\s+[^;{]*?\b(?:STDMETHODCALLTYPE|__stdcall|WINAPI)\s+(\w+)\s*\(', b):
        d, j = 1, m.end()
        while d: d += b[j] == '('; d -= b[j] == ')'; j += 1
        if re.match(r'\s*(?:CONST|const)?\s*(?:PURE|=\s*0)', b[j:]): out.append((m[1] or m[2] or m[3], count(b[m.end():j - 1])))
    return out
def load(folders):
    found = {}
    for f in folders:
        for h in sorted(f.glob('*.h')) + sorted(f.glob('*.H')):
            raw = h.read_text(errors='replace')
            if 'interface' not in raw and 'INTERFACE' not in raw: continue
            t = clean(raw)
            for m in re.finditer(r'(?:^|\n)\s*(?:interface\s+)?(?:[A-Z_0-9]+\s*\(\s*"?([0-9a-fA-F-]{36})?[^)\n]*\)\s*\n?\s*)?(?:interface\s+)?(?:\w+\s+)?\b(I[A-Z]\w+)\s*(?:final\s*)?:\s*(?:public\s+)?(\w+)\s*\{', t):
                name = m[2]
                if name not in found:
                    b = body(t, m.end() - 1); found[name] = [m[3], methods(b), (m[1] or '').lower(), h.name]
            for m in re.finditer(r'__CRT_UUID_DECL\s*\(\s*(\w+)\s*,([^)]*)\)', t):
                if m[1] in found and not found[m[1]][2]:
                    v = [int(x.strip().rstrip('uUlL'), 16) for x in m[2].split(',')]; found[m[1]][2] = '%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x' % tuple(v)
    return found
def microsoftOrder(l):       # Microsoft's compiler puts methods that share a name together, last one first
    out, done = [], set()
    for n, _ in l:
        if n not in done: done.add(n); out += [x for x in reversed(l) if x[0] == n]
    return out

R, F = load([real]), load(free); todo, seen, bad, same, skipped = list(wanted), set(), 0, 0, []
while todo:
    n = todo.pop(0)
    if n in seen or n in ('IUnknown', 'IDispatch', 'IInspectable'): continue
    seen.add(n)
    if n not in R or n not in F: skipped.append(n + (' (not in Microsoft\'s)' if n not in R else ' (not in the free ones)')); continue
    r, f = R[n], F[n]; todo += [r[0], f[0]]; a, b = microsoftOrder(r[1]), f[1]; what = []
    if r[0] != f[0]: what.append(f'built on {r[0]} / {f[0]}')
    if r[2] and f[2] and r[2] != f[2]: what.append(f'identifier {r[2]} / {f[2]}')
    strip = lambda l: [(re.sub(r'_+$', '', x), k) for x, k in l]
    if strip(a) != strip(b): i = next((i for i, (x, y) in enumerate(zip(strip(a), strip(b))) if x != y), min(len(a), len(b))); what.append(f'method {i + 1} of {len(a)}/{len(b)}: {a[i:i + 2]} / {b[i:i + 2]}')
    if what: bad += 1; print(f'DIFFERS {n} [{r[3]} / {f[3]}]: ' + '; '.join(what))
    else: same += 1
print(f'{same} interfaces the same, {bad} different.'); print('Not compared: ' + ', '.join(skipped) if skipped else 'All compared.')
