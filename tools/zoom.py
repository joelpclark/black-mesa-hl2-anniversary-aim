"""Measure Black Mesa's turn speed at each zoom level.
usage: zoom.py record <pid> <seconds> <out.csv>     (read-only; also analyzes the recording)
       zoom.py analyze <out.csv>
Records the view angle, the zoom level (field of view) and whether the plugin's enemy slowdown is on, about 200 times
a second. HL2's rule: turn speed = normal speed x zoomed field of view / normal field of view.
"""
import csv, ctypes, ctypes.wintypes as w, os, statistics, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plugin_state

ANGLES, ENTITIES = 0x4b89f0, 0x553d08       # engine.dll view angles; client.dll entity list (see strafe.py)
FOV, NORMAL_FOV = 0x123c, 0x1248            # from the plugin's log line "Zoom: ... (fov +, ... normal +)"
HL2_SPEED = 247.0
WINDOW = 0.5


def record(pid, secs, out):
    k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    psapi = ctypes.WinDLL('psapi', use_last_error=True)
    h = k32.OpenProcess(0x0410, False, pid)
    mods, needed = (ctypes.c_void_p * 4096)(), w.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(needed), 3)
    base = {}
    for m in mods[:needed.value // ctypes.sizeof(ctypes.c_void_p)]:
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
        for key, end in (('engine', r'black mesa\bin\engine.dll'), ('client', r'bms\bin\client.dll'), ('mod', r'addons\hl2aim.dll')):
            if name.value.lower().endswith(end):
                base[key] = (m, name.value)

    def rd(addr, fmt):
        buf, got = ctypes.create_string_buffer(struct.calcsize(fmt)), ctypes.c_size_t()
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, len(buf), ctypes.byref(got)):
            raise OSError('could not read the game at 0x%x' % addr)
        return struct.unpack(fmt, buf.raw)

    gate = base['mod'][0] + plugin_state.export_rva(base['mod'][1]) + plugin_state.GATE
    rows, t0 = [], time.perf_counter()
    while (t := time.perf_counter() - t0) < secs:
        lst, = rd(base['client'][0] + ENTITIES, '<I')
        player = rd(lst + 16 + 4, '<I')[0] if lst else 0
        if player:
            pitch, yaw = rd(base['engine'][0] + ANGLES, '<2f')
            rows.append((t, pitch, yaw, rd(player + FOV, '<i')[0], rd(player + NORMAL_FOV, '<i')[0], rd(gate, '<I')[0]))
        time.sleep(0.004)
    with open(out, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(['t', 'pitch', 'yaw', 'fov', 'normal_fov', 'slowdown'])
        c.writerows(('%.4f' % r[0], '%.4f' % r[1], '%.4f' % r[2], *r[3:]) for r in rows)


def analyze(path):
    with open(path) as f:
        rows = [(float(r['t']), float(r['yaw']), int(r['fov']) or int(r['normal_fov']), int(r['normal_fov']), int(r['slowdown']))
                for r in csv.DictReader(f)]
    print('%d samples over %.1f s, normal field of view %s' % (len(rows), rows[-1][0], sorted({r[3] for r in rows})))
    levels, start, j = {}, 0, 0
    turned = [0.0]
    for a, b in zip(rows, rows[1:]):
        turned.append(turned[-1] + (b[1] - a[1] + 180) % 360 - 180)
    settled = 0.0
    for i, r in enumerate(rows):
        if i and r[2] != rows[i - 1][2]:
            settled, start = r[0] + 0.6, i      # zooming in or out takes up to 0.5 s
        while rows[j][0] < r[0] - WINDOW:
            j += 1
        if j < start or rows[j][0] < settled or r[0] - rows[j][0] < WINDOW * 0.9 or any(x[4] for x in rows[j:i + 1]):
            continue
        levels.setdefault((r[2], r[3]), []).append(abs(turned[i] - turned[j]) / (r[0] - rows[j][0]))
    for (fov, normal), speeds in sorted(levels.items(), reverse=True):
        top = statistics.quantiles(speeds, n=50)[-1] if len(speeds) > 50 else max(speeds)
        if top < 1:
            print('field of view %3d of %d: no turning' % (fov, normal))
            continue
        steady = [s for s in speeds if s > top * 0.95]
        print('field of view %3d of %d: full-stick turn %6.1f deg/s (%.1f s of it), HL2 rule %6.1f'
              % (fov, normal, statistics.median(steady), len(steady) * rows[-1][0] / len(rows), HL2_SPEED * fov / normal))


if __name__ == '__main__':
    if len(sys.argv) == 5 and sys.argv[1] == 'record':
        record(int(sys.argv[2]), float(sys.argv[3]), sys.argv[4])
        analyze(sys.argv[4])
    elif len(sys.argv) == 3 and sys.argv[1] == 'analyze':
        analyze(sys.argv[2])
    else:
        sys.exit(__doc__)
