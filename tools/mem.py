"""Read-only process memory helper for a 32-bit Source game.
usage:
  mem.py <pid> mods                      list module bases (client/engine)
  mem.py <pid> ptr <module> <rva> [off...]  follow pointer chain; prints each step
  mem.py <pid> dump <hexaddr> <n> <out>  dump raw bytes to file
  mem.py <pid> f32 <hexaddr> [count]     read floats
"""
import ctypes, ctypes.wintypes as w, struct, sys

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
pid = int(sys.argv[1]); cmd = sys.argv[2]
h = k32.OpenProcess(0x0400 | 0x0010, False, pid)
if not h:
    sys.exit(f'OpenProcess failed {ctypes.get_last_error()}')

def modules():
    mods = (ctypes.c_void_p * 4096)(); needed = w.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(needed), 3)
    out = {}
    for m in mods[: needed.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
        out[name.value.lower()] = m
    return out

def read(addr, n):
    buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)):
        sys.exit(f'read failed at {hex(addr)}: {ctypes.get_last_error()}')
    return buf.raw

def find_mod(sub):
    for n, b in modules().items():
        if n.endswith(sub.lower()):
            return n, b
    sys.exit(f'module {sub} not found')

if cmd == 'mods':
    for n, b in modules().items():
        if any(k in n for k in ('client.dll', 'engine.dll', 'server.dll')):
            print(hex(b), n)
elif cmd == 'ptr':
    n, base = find_mod(sys.argv[3])
    addr = base + int(sys.argv[4], 16)
    print(f'{n} base {hex(base)}; start {hex(addr)}')
    for off in sys.argv[5:]:
        val = struct.unpack('<I', read(addr, 4))[0]
        print(f'  [{hex(addr)}] = {hex(val)}')
        addr = val + int(off, 16)
        print(f'  + {off} -> {hex(addr)}')
    val = struct.unpack('<I', read(addr, 4))[0]
    print(f'  [{hex(addr)}] = {hex(val)}  (as float {struct.unpack("<f", read(addr, 4))[0]:.6g})')
elif cmd == 'dump':
    open(sys.argv[5], 'wb').write(read(int(sys.argv[3], 16), int(sys.argv[4])))
elif cmd == 'f32':
    a = int(sys.argv[3], 16); c = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    print(struct.unpack(f'<{c}f', read(a, 4 * c)))
