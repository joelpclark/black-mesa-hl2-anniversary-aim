"""Read-only: sample a Source game's view angles (engine cl.viewangles) and measure turn speed.
usage: spin.py <pid> <engine-rva-hex> <seconds> <out.csv> [client-gpGlobals-ptr-rva-hex]
Also records the physical controller's right stick (XInput) when one is connected.
Prints the fastest sustained yaw and pitch rates (deg/s) over 0.5 s windows, plus the plateau
(median of all windows within 5% of the max), which is the full-stick turn rate.
"""
import ctypes, ctypes.wintypes as w, struct, sys, time, statistics

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
pid, rva, secs, out = int(sys.argv[1]), int(sys.argv[2], 16), float(sys.argv[3]), sys.argv[4]
h = k32.OpenProcess(0x0400 | 0x0010, False, pid)
mods = (ctypes.c_void_p * 4096)(); needed = w.DWORD()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(needed), 3)
eng = None
for m in mods[: needed.value // ctypes.sizeof(ctypes.c_void_p)]:
    if not m:
        continue
    name = ctypes.create_unicode_buffer(260)
    psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
    if name.value.lower().endswith(r'\bin\engine.dll'):
        eng = m
addr = eng + rva
buf = ctypes.create_string_buffer(12); got = ctypes.c_size_t()
# optional: client gpGlobals pointer RVA (argv[5]) to also record the engine frame counter
fcaddr = None
if len(sys.argv) > 5:
    cl = None
    for m in mods[: needed.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
        low = name.value.lower()
        # the game's own client: hl2_complete (HL2 Anniversary) or bms (Black Mesa)
        if low.endswith(r'hl2_complete\bin\client.dll') or low.endswith(r'bms\bin\client.dll'):
            cl = m
    pb = ctypes.create_string_buffer(4)
    k32.ReadProcessMemory(h, ctypes.c_void_p(cl + int(sys.argv[5], 16)), pb, 4, ctypes.byref(got))
    fcaddr = struct.unpack('<I', pb.raw)[0] + 4
fcb = ctypes.create_string_buffer(4)
frames = []

# physical controller right stick via XInput (first connected pad), -1..1; blank if unavailable
class _GP(ctypes.Structure):
    _fields_ = [('b', ctypes.c_ushort), ('lt', ctypes.c_ubyte), ('rt', ctypes.c_ubyte),
                ('lx', ctypes.c_short), ('ly', ctypes.c_short), ('rx', ctypes.c_short), ('ry', ctypes.c_short)]
class _ST(ctypes.Structure):
    _fields_ = [('pkt', ctypes.c_uint), ('gp', _GP)]
try:
    _xi = ctypes.windll.xinput1_4
    _pad = next(i for i in range(4) if _xi.XInputGetState(i, ctypes.byref(_ST())) == 0)
except Exception:
    _xi, _pad = None, None
_st = _ST()
sticks = []

samples = []
t0 = time.perf_counter()
while True:
    t = time.perf_counter() - t0
    if t > secs:
        break
    k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, 12, ctypes.byref(got))
    p, y, r = struct.unpack('<3f', buf.raw)
    samples.append((t, p, y))
    if fcaddr:
        k32.ReadProcessMemory(h, ctypes.c_void_p(fcaddr), fcb, 4, ctypes.byref(got))
        frames.append(struct.unpack('<i', fcb.raw)[0])
    if _pad is not None and _xi.XInputGetState(_pad, ctypes.byref(_st)) == 0:
        sticks.append((_st.gp.rx / 32767.0, _st.gp.ry / 32767.0))
    else:
        sticks.append(('', ''))
    time.sleep(0.002)

# unwrap yaw
uy, prev, acc = [], None, 0.0
for t, p, y in samples:
    if prev is not None:
        d = y - prev
        if d > 180: d -= 360
        if d < -180: d += 360
        acc += d
    prev = y
    uy.append(acc)
with open(out, 'w') as f:
    f.write('t,pitch,yaw,yaw_unwrapped,framecount,stick_x,stick_y\n')
    for k, ((t, p, y), u) in enumerate(zip(samples, uy)):
        fc = frames[k] if frames else ''
        sx, sy = sticks[k]
        sx = f'{sx:.4f}' if sx != '' else ''
        sy = f'{sy:.4f}' if sy != '' else ''
        f.write(f'{t:.4f},{p:.4f},{y:.4f},{u:.4f},{fc},{sx},{sy}\n')

def rates(vals):
    res, j = [], 0
    for i in range(len(samples)):
        while j < len(samples) and samples[j][0] - samples[i][0] < 0.5:
            j += 1
        if j >= len(samples):
            break
        dt = samples[j][0] - samples[i][0]
        res.append(abs(vals[j] - vals[i]) / dt)
    return res

for label, vals in (('yaw', uy), ('pitch', [s[1] for s in samples])):
    r = rates(vals)
    if not r:
        continue
    mx = max(r)
    plateau = [x for x in r if x >= 0.95 * mx]
    print(f'{label}: max {mx:.1f} deg/s, plateau median {statistics.median(plateau):.1f} deg/s '
          f'({len(plateau)} windows), total turned {abs(vals[-1]-vals[0]):.0f} deg')
print(f'{len(samples)} samples over {samples[-1][0]:.1f} s ({len(samples)/samples[-1][0]:.0f}/s)')
