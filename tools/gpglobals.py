"""Read-only: dump Black Mesa's client gpGlobals struct twice, 1 s apart, to identify each field."""
import ctypes, ctypes.wintypes as w, struct, sys, time

PROCESS_QUERY_INFORMATION, PROCESS_VM_READ = 0x0400, 0x0010
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)

pid = int(sys.argv[1])
ptr_rva = int(sys.argv[2], 16)  # RVA of the gpGlobals pointer in client.dll

h = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
if not h:
    sys.exit(f'OpenProcess failed {ctypes.get_last_error()}')

mods = (ctypes.c_void_p * 2048)()
needed = w.DWORD()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(needed), 3)
client = None
for m in mods[: needed.value // ctypes.sizeof(ctypes.c_void_p)]:
    if not m:
        continue
    name = ctypes.create_unicode_buffer(260)
    psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
    if name.value.lower().endswith(r'bms\bin\client.dll'):
        client = m
        print('client.dll base', hex(m), name.value)
if not client:
    sys.exit('client.dll not found')

def read(addr, n):
    buf = ctypes.create_string_buffer(n)
    got = ctypes.c_size_t()
    if not k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)):
        sys.exit(f'read failed at {hex(addr)}: {ctypes.get_last_error()}')
    return buf.raw

gp = struct.unpack('<I', read(client + ptr_rva, 4))[0]
print('gpGlobals ->', hex(gp))
a = read(gp, 0x40); time.sleep(1.0); b = read(gp, 0x40)
print(f'{"off":>4} {"as float t0":>14} {"as float t1":>14} {"as int t0":>12} {"as int t1":>12}')
for off in range(0, 0x40, 4):
    fa, fb = struct.unpack_from('<f', a, off)[0], struct.unpack_from('<f', b, off)[0]
    ia, ib = struct.unpack_from('<i', a, off)[0], struct.unpack_from('<i', b, off)[0]
    print(f'0x{off:02x} {fa:14.6g} {fb:14.6g} {ia:12d} {ib:12d}')
k32.CloseHandle(h)
