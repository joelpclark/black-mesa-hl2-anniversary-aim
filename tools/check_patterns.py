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
print('ALL CHECKS PASS' if ok else 'CHECK FAILED')
sys.exit(0 if ok else 1)
