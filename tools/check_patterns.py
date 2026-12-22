"""Offline check of the plugin's search steps against a client.dll on disk (mirrors src/camera_fix.cpp).
usage: python check_patterns.py "<Black Mesa>/bms/bin/client.dll"
"""
import re, struct, sys

data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3c)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
secs = {}
for i in range(nsec):
    o = pe + 24 + optsz + i * 40
    name = data[o:o + 8].rstrip(b'\0').decode()
    vsz, va, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
    secs[name] = (va, vsz, raw, rsz)

def sec_bytes(name):
    va, vsz, raw, rsz = secs[name]
    return data[raw:raw + min(vsz, rsz)], base + va

text, text_va = sec_bytes('.text')
rdata, rdata_va = sec_bytes('.rdata')
ok = True

s = b'Gyro input: %f, %f\0'
hits = [m.start() for m in re.finditer(re.escape(s), rdata)]
print('1. anchor string matches:', len(hits)); ok &= len(hits) == 1
str_va = rdata_va + hits[0]
push = b'\x68' + struct.pack('<I', str_va)
pushes = [m.start() for m in re.finditer(re.escape(push), text)]
print('   pushes of it:', len(pushes), [hex(text_va + p) for p in pushes]); ok &= len(pushes) == 1

p = pushes[0]; fn = None
while p > 3 and p > pushes[0] - 0x400:
    if text[p:p + 3] == b'\x55\x8b\xec' and (text[p - 1] in (0xCC, 0xC3) or text[p - 3] == 0xC2):
        fn = p; break
    p -= 1
print('   function start:', hex(text_va + fn) if fn is not None else None); ok &= fn is not None

m = re.search(rb'\x8b\x0d(....)\x8b\x15....\xf3\x0f\x59\x41\x1c', text[fn:fn + 0x200], re.S)
print('2. gpGlobals pointer:', hex(struct.unpack('<I', m.group(1))[0]) if m else None); ok &= m is not None

target = text_va + fn
calls = []
for m in re.finditer(rb'\xe8', text):
    i = m.start()
    if i + 5 <= len(text) and text_va + i + 5 + struct.unpack_from('<i', text, i + 1)[0] == target:
        calls.append(text_va + i)
print('3. calls to it:', len(calls), [hex(c) for c in calls]); ok &= len(calls) == 1

# --- v0.2: Black Mesa's view pull (mirrors MagnetismRemoveInstall in src/aim_assist.cpp)
def str_va(s):
    h = [m.start() for m in re.finditer(re.escape(s.encode() + b'\0'), rdata)]
    return rdata_va + h[0] if h else None

def pushes_of(va):
    return [m.start() for m in re.finditer(re.escape(b'\x68' + struct.pack('<I', va)), text)]

def func_start(p):
    q = p
    while q > 3 and q > p - 0x400:
        if text[q:q + 3] == b'\x55\x8b\xec' and (text[q - 1] in (0xCC, 0xC3) or text[q - 3] == 0xC2):
            return q
        q -= 1
    return None

def pushes_in(fn, s):
    va = str_va(s)
    return va is not None and (b'\x68' + struct.pack('<I', va)) in text[fn:fn + 0x100]

m1 = str_va('sk_autoaim_magnetism1')
print('4. magnetism cvar string:', hex(m1) if m1 else None); ok &= m1 is not None
cands = set()
for p in pushes_of(m1) if m1 else []:
    fn2 = func_start(p)
    if fn2 is not None and pushes_in(fn2, 'sk_autoaim_magnetism2') and pushes_in(fn2, 'sk_autoaim_magnetism3'):
        cands.add(fn2)
print('   functions using all three skill cvars:', [hex(text_va + c) for c in cands]); ok &= len(cands) == 1
if len(cands) == 1:
    target = text_va + cands.pop()
    mcalls = []
    for m in re.finditer(rb'\xe8', text):
        i = m.start()
        if i + 5 <= len(text) and text_va + i + 5 + struct.unpack_from('<i', text, i + 1)[0] == target:
            mcalls.append(text_va + i)
    print('5. calls to it:', len(mcalls), [hex(c) for c in mcalls]); ok &= len(mcalls) == 1

# --- v0.2: interfaces and network names the slowdown looks up at run time
for s in ('VClientEntityList003', 'm_fOnTarget', 'm_hAutoAimTarget', 'm_vecAutoAimPoint', 'm_vecOrigin',
          'm_vecViewOffset[0]', 'm_hActiveWeapon', 'CWeapon_357', 'CBlackMesaPlayer'):
    found = str_va(s) is not None
    print('6. string %-22s %s' % (s, 'present' if found else 'MISSING')); ok &= found
print('ALL CHECKS PASS' if ok else 'CHECK FAILED')
sys.exit(0 if ok else 1)
