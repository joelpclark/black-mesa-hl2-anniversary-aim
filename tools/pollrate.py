"""Read-only: how often Black Mesa's input system refreshes Steam Input data, per rendered frame.
usage: pollrate.py <bms pid> [seconds]

inputsystem.dll's PollInputState (interface slot 0x30, 0x100021a0) increments a counter at object+0x2938
and is the only caller of the function that calls SteamInput()->RunFrame and GetAnalogActionData and stores
the results (0x10005a20). The object is the static at inputsystem RVA 0x24988.
Compared with the client's gpGlobals->framecount (client RVA 0x553a00 -> +0x04).
"""
import ctypes, ctypes.wintypes as w, struct, sys, time

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
pid = int(sys.argv[1]); secs = float(sys.argv[2]) if len(sys.argv) > 2 else 5
h = k32.OpenProcess(0x0400 | 0x0010, False, pid)
mods = (ctypes.c_void_p * 4096)(); n = w.DWORD()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(n), 3)
base = {}
for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
    if not m:
        continue
    b = ctypes.create_unicode_buffer(260)
    psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), b, 260)
    low = b.value.lower()
    if low.endswith(r'black mesa\bin\inputsystem.dll'):
        base['is'] = m
    if low.endswith(r'bms\bin\client.dll'):
        base['cl'] = m


def u32(a):
    buf = ctypes.create_string_buffer(4); g = ctypes.c_size_t()
    k32.ReadProcessMemory(h, ctypes.c_void_p(a), buf, 4, ctypes.byref(g))
    return struct.unpack('<I', buf.raw)[0]


polls = base['is'] + 0x24988 + 0x2938
frames = u32(base['cl'] + 0x553a00) + 0x04
p0, f0, t0 = u32(polls), u32(frames), time.perf_counter()
time.sleep(secs)
p1, f1, t1 = u32(polls), u32(frames), time.perf_counter()
dp, df, dt = p1 - p0, f1 - f0, t1 - t0
print(f'{dp} polls, {df} frames in {dt:.2f} s: {dp / dt:.1f} polls/s, {df / dt:.1f} fps, '
      f'{dp / df if df else float("nan"):.3f} polls per frame')
