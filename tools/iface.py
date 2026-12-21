"""Find a Source interface's implementation object in a PE on disk.
Finds the version string (e.g. VEngineClient015), the code that pushes it (InterfaceReg ctor call),
the factory function pushed next to it, and the object that factory returns (mov eax, imm32; ret).
usage: iface.py <dll> <name-prefix>
"""
import struct, sys

data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3c)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + optsz + i * 40
    name = data[o:o + 8].rstrip(b'\0').decode()
    vsz, va, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
    secs.append((name, va, vsz, raw, rsz))

def off2va(off):
    for n, va, vsz, raw, rsz in secs:
        if raw <= off < raw + rsz:
            return base + va + off - raw
def va2off(v):
    r = v - base
    for n, va, vsz, raw, rsz in secs:
        if va <= r < va + rsz:
            return raw + r - va

prefix = sys.argv[2].encode()
i = data.find(prefix)
while i >= 0:
    end = data.index(b'\0', i)
    s = data[i:end].decode(errors='replace')
    sva = off2va(i)
    print(f'string {s!r} at VA {hex(sva)}')
    pat = b'\x68' + struct.pack('<I', sva)
    j = data.find(pat)
    while j >= 0:
        ctx = data[j - 16:j + 24]
        print(f'  push at VA {hex(off2va(j))}: {ctx.hex(" ")}')
        # look for another push imm32 within 12 bytes around: the factory function
        for k in range(j - 12, j + 16):
            if data[k] == 0x68 and k != j:
                fva = struct.unpack_from('<I', data, k + 1)[0]
                fo = va2off(fva)
                if fo:
                    code = data[fo:fo + 8]
                    if code[0] == 0xB8 and code[5] == 0xC3:
                        obj = struct.unpack_from('<I', code, 1)[0]
                        print(f'    factory {hex(fva)}: mov eax,{hex(obj)}; ret  -> object VA {hex(obj)} (RVA {hex(obj - base)})')
        j = data.find(pat, j + 1)
    i = data.find(prefix, end)
print('image base', hex(base))
