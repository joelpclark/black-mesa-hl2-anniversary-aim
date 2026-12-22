"""Frame times and view jumps in Black Mesa, with or without the plugin. Read-only, and lighter than the other recorders:
two small reads per look, no controller polling.

usage: frametimes.py record <pid> <seconds> <out.csv>
       frametimes.py report <a.csv> [b.csv ...]
"""
import csv, math, statistics as st, sys

GLOBALS, ANGLES = 0x553a00, 0x4b89f0  # client.dll -> gpGlobals pointer, engine.dll -> view angles


def record(pid, secs, out):
    import ctypes, ctypes.wintypes as w, struct, time
    k32, psapi = ctypes.WinDLL('kernel32', use_last_error=True), ctypes.WinDLL('psapi', use_last_error=True)
    k32.OpenProcess.restype = ctypes.c_void_p
    h = k32.OpenProcess(0x0400 | 0x0010, False, pid)  # query + read only
    if not h:
        sys.exit('could not open the game process')
    h = ctypes.c_void_p(h)
    mods, n = (ctypes.c_void_p * 4096)(), w.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(n), 3)
    at = {}
    for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
        name = ctypes.create_unicode_buffer(260)
        if m and psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260):
            low = name.value.lower()
            for key, end in (('client', r'bms\bin\client.dll'), ('engine', r'black mesa\bin\engine.dll'), ('plugin', 'hl2aim.dll')):
                if low.endswith(end): at[key] = m
    if 'client' not in at or 'engine' not in at:
        sys.exit('Black Mesa is not running')
    print('plugin loaded:', 'plugin' in at)
    buf, got = ctypes.create_string_buffer(12), ctypes.c_size_t()

    def rd(a, fmt):
        size = struct.calcsize(fmt)
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(a), buf, size, ctypes.byref(got)):
            return None
        return struct.unpack(fmt, buf.raw[:size])

    rows, t0 = {}, time.perf_counter()
    while time.perf_counter() - t0 < secs:
        p = rd(at['client'] + GLOBALS, '<I')
        g = rd(p[0], '<fi') if p and p[0] else None
        v = rd(at['engine'] + ANGLES, '<2f') if g else None
        if v:
            rows[g[1]] = (g[0], *v)
        time.sleep(0.004)
    with open(out, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(['frame', 'realtime', 'pitch', 'yaw'])
        c.writerows([k, *(f'{x:.5f}' for x in v)] for k, v in rows.items())
    print(f'{len(rows)} frames -> {out}')


def report(path):
    with open(path) as f:
        R = [tuple(float(r[k]) for k in ('frame', 'realtime', 'pitch', 'yaw')) for r in csv.DictReader(f)]
    d = [(b[1], b[1] - a[1], math.hypot(b[2] - a[2], (b[3] - a[3] + 180) % 360 - 180))
         for a, b in zip(R, R[1:]) if b[0] == a[0] + 1 and b[1] > a[1]]
    loads = [t for t, v, _ in d if v >= .6]  # loading or a reload; leave out 0.5 s before to 2 s after
    d = [x for x in d if x[1] < .6 and not any(-.5 <= x[0] - t <= 2 for t in loads)]
    if len(d) < 100:
        return print(f'{path}: too few frames')
    x = sorted(v for _, v, _ in d)
    mins = sum(x) / 60
    q = [1000 * x[int(len(x) * p)] for p in (.05, .5, .95, .99)]
    stalls = [t for t, v, _ in d if v >= .05]
    long = sum(v >= .1 for v in x)
    jumps = [a for _, v, a in d if v >= .05 and a > 8]
    print(f'{path}: {mins:.2f} min of play, {len(loads)} loading freezes left out')
    print('  frame time ms: 5%% %.1f, middle %.1f, 95%% %.1f, 99%% %.1f' % tuple(q))
    print(f'  stalls of 50-600 ms: {len(stalls)} ({len(stalls) / mins:.1f} per min), {long} of them 100 ms or more ({long / mins:.1f} per min); view moved more than 8 deg in {len(jumps)}')
    if len(stalls) >= 6:
        P = 2.002
        best = max(sum(abs((t - o) / P - round((t - o) / P)) * P < .1 for t in stalls) for o in [.05 * i for i in range(41)])
        print(f'  on a 2-second beat: {best} of {len(stalls)} (chance alone: about {len(stalls) * .2 / P:.0f})')


if __name__ == '__main__':
    if len(sys.argv) == 5 and sys.argv[1] == 'record':
        record(int(sys.argv[2]), float(sys.argv[3]), sys.argv[4])
        report(sys.argv[4])
    elif len(sys.argv) >= 3 and sys.argv[1] == 'report':
        for p in sys.argv[2:]:
            report(p)
    else:
        sys.exit(__doc__)
