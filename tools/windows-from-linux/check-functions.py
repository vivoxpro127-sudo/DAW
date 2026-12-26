#!/usr/bin/env python3
"""Does every Windows function the program asks for exist in real Windows, in the library it names?
Wine lets a program start with functions missing; Windows does not.
Use: check-functions.py program.exe folder-of-Microsoft-.lib-files
The .lib files come from Microsoft's NuGet package Microsoft.Windows.SDK.CPP.x64 (c/um/x64), fetched by prepare.sh. They are only read."""
import pathlib, re, struct, subprocess, sys

# In the older of the two versions of comctl32 every Windows holds, these are missing: the program must ask for version 6.
ONLY_IN_VERSION_6 = {'TaskDialog', 'TaskDialogIndirect', 'LoadIconMetric', 'LoadIconWithScaleDown', 'DrawShadowText', 'HIMAGELIST_QueryInterface', 'ImageList_CoCreateInstance'}

def functions(lib):
    b = lib.read_bytes(); at = 8
    while at + 60 <= len(b):
        size = int(b[at + 48:at + 58]); d = b[at + 60:at + 60 + size]; at += 60 + size + (size & 1)
        if d[:4] != b'\0\0\xff\xff' or len(d) < 20: continue
        ordinal, kind = struct.unpack('<HH', d[16:20]); words = d[20:].split(b'\0'); name, dll, how = words[0].decode(), words[1].decode().lower(), (kind >> 2) & 7
        if how == 2: name = name.lstrip('?@_')
        if how == 3: name = name.lstrip('?@_').split('@')[0]
        if how == 4 and len(words) > 2: name = words[2].decode()
        yield dll, name             # some old libraries are listed by number, but Windows holds their names too

exe, libs = sys.argv[1], pathlib.Path(sys.argv[2]); real = {}
for lib in libs.iterdir():
    if lib.suffix.lower() == '.lib':
        for dll, name in functions(lib): real.setdefault(dll, set()).add(name)
text = subprocess.run(['x86_64-w64-mingw32-objdump', '-p', exe], capture_output=True, text=True).stdout
dll, asked, bad, unknown = '', 0, [], {}
for line in text.splitlines():
    if m := re.match(r'\s+DLL Name: (\S+)', line): dll = m[1].lower()
    elif dll and (m := re.match(r'\t[0-9a-f]+\t\s*(\d+)\s+(\S+)$', line)):
        asked += 1
        if dll not in real: unknown[dll] = unknown.get(dll, 0) + 1
        elif m[2] not in real[dll]: bad.append(f'{dll}: {m[2]}')
raw = pathlib.Path(exe).read_bytes(); six = b'Microsoft.Windows.Common-Controls' in raw
bad += [f'comctl32.dll: {n} needs the note asking for version 6' for n in sorted(ONLY_IN_VERSION_6) if not six and re.search(rf'\b{n}\b', text)]
print(f'{asked} functions asked for, {len(real)} Windows libraries known.')
for d, n in unknown.items(): print(f'  not in Microsoft\'s lists, so not checked: {d} ({n})')
print('\n'.join('  MISSING ' + b for b in bad) if bad else 'All checked functions exist.'); sys.exit(bool(bad))
