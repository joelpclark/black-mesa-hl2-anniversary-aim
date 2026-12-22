"""Read-only: record the aim-assist state the server sends to the client, against crosshair angle to the target.
usage: aimgate.py <pid> hl2|bm <seconds> <out.csv>

Per sample: view angles (engine), m_fOnTarget, m_bAutoAimTarget, whether m_hAutoAimTarget resolves to an
entity, the horizontal (yaw) angle from the crosshair to that entity's origin (use left/right sweeps), and the
distance. In HL2, m_vecAutoAimPoint lies on the crosshair ray (measured), so it doesn't mark the target's centre;
its angle is still recorded as offsetAimPt. Offsets traced 2026-12-21 (see research/findings.md):

                       HL2 hl2_complete client         Black Mesa bms client
local player           [client+0x4a3a70]               entity 1 of list [client+0x553d08]
m_fOnTarget            +0x1060 (byte)                  +0x1250 (byte)
m_hAutoAimTarget       +0x148c                         +0x1704
m_vecAutoAimPoint      +0x1490                         +0x1708
m_bAutoAimTarget       +0x149e (byte)                  +0x1714 (byte)
network origin         +0x334                          +0x33c
view offset z          +0xec                           +0xf4
entity list            [client+0x47852c], 12-bit idx   [client+0x553d08], 13-bit idx; 16-byte entries
view angles            engine+0x491bac                 engine+0x4b89f0
"""
import ctypes, ctypes.wintypes as w, math, struct, sys, time

G = {
    'hl2': dict(client=r'hl2_complete\bin\client.dll', engine=r'half-life 2\bin\engine.dll', ang=0x491bac,
                player=('global', 0x4a3a70), elist=0x47852c, idxbits=12,
                on=0x1060, h=0x148c, pt=0x1490, b=0x149e, org=0x334, voz=0xec),
    'bm': dict(client=r'bms\bin\client.dll', engine=r'black mesa\bin\engine.dll', ang=0x4b89f0,
               player=('entity1', None), elist=0x553d08, idxbits=13,
               on=0x1250, h=0x1704, pt=0x1708, b=0x1714, org=0x33c, voz=0xf4),
}
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
pid, game, secs, out = int(sys.argv[1]), sys.argv[2], float(sys.argv[3]), sys.argv[4]
g = G[game]
h = k32.OpenProcess(0x0400 | 0x0010, False, pid)
mods = (ctypes.c_void_p * 4096)(); n = w.DWORD()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(n), 3)
cl = en = None
for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
    if not m:
        continue
    b = ctypes.create_unicode_buffer(260)
    psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), b, 260)
    low = b.value.lower()
    if low.endswith(g['client']):
        cl = m
    if low.endswith(g['engine']):
        en = m
if not (cl and en):
    sys.exit('modules not found')


def rd(a, n):
    buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    k32.ReadProcessMemory(h, ctypes.c_void_p(a), buf, n, ctypes.byref(got))
    return buf.raw


u32 = lambda a: struct.unpack('<I', rd(a, 4))[0]
f3 = lambda a: struct.unpack('<3f', rd(a, 12))


def entity(idx):
    lst = u32(cl + g['elist'])
    return u32(lst + idx * 16 + 4)


def resolve(handle):
    if handle == 0xFFFFFFFF:
        return 0
    mask = (1 << g['idxbits']) - 1
    lst = u32(cl + g['elist'])
    idx, serial = handle & mask, handle >> g['idxbits']
    if u32(lst + idx * 16 + 8) != serial:
        return 0
    return u32(lst + idx * 16 + 4)


def player():
    kind, rva = g['player']
    return u32(cl + rva) if kind == 'global' else entity(1)


rows = []
t0 = time.perf_counter()
while time.perf_counter() - t0 < secs:
    t = time.perf_counter() - t0
    p = player()
    if p:
        pitch, yaw, _ = f3(en + g['ang'])
        ox, oy, oz = f3(p + g['org'])
        ez = oz + struct.unpack('<f', rd(p + g['voz'], 4))[0]
        on, bt = rd(p + g['on'], 1)[0], rd(p + g['b'], 1)[0]
        ent = resolve(u32(p + g['h']))
        ax, ay, az = f3(p + g['pt'])
        yoff = float('nan'); tdist = float('nan')
        if ent:
            tx, ty, tz = f3(ent + g['org'])
            tyaw = math.degrees(math.atan2(ty - oy, tx - ox))
            yoff = (yaw - tyaw + 180.0) % 360.0 - 180.0
            tdist = math.hypot(tx - ox, ty - oy)
        dx, dy, dz = ax - ox, ay - oy, az - ez
        dist = math.sqrt(dx * dx + dy * dy + dz * dz)
        off = float('nan')
        if ent and dist > 1:
            cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
            cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            fx, fy, fz = cp * cy, cp * sy, -sp
            dot = (fx * dx + fy * dy + fz * dz) / dist
            off = math.degrees(math.acos(max(-1.0, min(1.0, dot))))
        rows.append((t, pitch, yaw, on, bt, 1 if ent else 0, tdist, yoff, off))
    time.sleep(0.01)

with open(out, 'w') as f:
    f.write('t,pitch,yaw,onTarget,autoAimTarget,hasTarget,targetDist2D,yawOffsetDeg,offsetAimPt\n')
    for r in rows:
        f.write('%.4f,%.3f,%.3f,%d,%d,%d,%.1f,%.3f,%.3f\n' % r)
withT = [r for r in rows if r[5]]
print(f'{len(rows)} samples; target present in {len(withT)}' + (f'; distance {min(r[6] for r in withT):.0f}-{max(r[6] for r in withT):.0f}' if withT else ''))
for label, col in (('m_bAutoAimTarget', 4), ('m_fOnTarget', 3)):
    on = [r[7] for r in withT if r[col] and not math.isnan(r[7])]
    off = [r[7] for r in withT if not r[col] and not math.isnan(r[7])]
    # yaw offset is signed; report the range where the flag is set
    if on:
        print(f'{label}: set in {len(on)} samples, yaw offset {min(on):+.2f} to {max(on):+.2f} deg; '
              f'clear with target present: {len(off)} samples' + (f', yaw offset {min(off):+.2f} to {max(off):+.2f} deg' if off else ''))
    else:
        print(f'{label}: never set')
