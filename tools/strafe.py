"""Measure the strafe pull: how fast the view turns toward a target while strafing with the right stick at rest.

usage: strafe.py record <pid> hl2|bm <seconds> <out.csv>     (read-only; also analyzes the recording)
       strafe.py analyze <file.csv> [more.csv ...]

For Black Mesa (plugin v0.4 or later) the target flag and aim point are the plugin's own, and every gun shot is
listed too, in <out>_shots.csv: gun, where it was aimed, where it went, and whether HL2's rules say it should bend.
<out>_health.csv lists each health change of the game's current target.

HL2's pull (hl2_complete client 0x10166b30) turns yaw toward the server's aim point by up to
    frametime x 300 x 0.03 x speedF x strafeF x alignF     (9 deg/s at most)
It is called from HL2's Steam Input function, which runs both per frame and per tick. If only one of those calls
counts, the pull peaks at 9 deg/s; if both do, at about 18. `times` below is the measured pull divided by the formula
for one call per frame.
"""
import csv, math, statistics as st, sys

import plugin_state

FIELDS = ['t', 'frame', 'realtime', 'pitch', 'yaw', 'rx', 'ry', 'x', 'y', 'z', 'vx', 'vy', 'vz', 'eye',
          'flag', 'onTarget', 'hasTarget', 'ax', 'ay', 'az', 'tx', 'ty', 'tz']
REST = 0.25  # right stick deflection that Steam's dead zone (~33%) ignores


def forward(pitch, yaw):
    p, y = math.radians(pitch), math.radians(yaw)
    return math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), -math.sin(p)


def ramp(v, a, b, c, d):
    """Source's RemapValClamped."""
    f = max(0.0, min(1.0, (v - a) / (b - a)))
    return c + (d - c) * f


def wrap(a):
    return (a + 180) % 360 - 180


def pull_rate(pitch, yaw, vel, to_aim):
    """HL2's pull in deg/s for one call per frame, and the yaw still to go."""
    f = forward(pitch, yaw)
    speed, dist = math.hypot(*vel), math.hypot(*to_aim)
    if speed < 1e-3 or dist < 1e-3:
        return 0.0, 0.0
    dot = lambda a, b, n: sum(i * j for i, j in zip(a, b)) / n
    rate = (300 * 0.03 * ramp(speed, 20, 100, 0, 1) * ramp(abs(dot(f, vel, speed)), 0.707, 0.975, 1, 0) ** 2
            * ramp(abs(dot(f, to_aim, dist)), 0.8, 1, 0, 1))
    return rate, wrap(math.degrees(math.atan2(to_aim[1], to_aim[0])) - yaw)


# ------------------------------------------------------------------------------------------------ recording
def record(pid, game, secs, out):
    import ctypes, ctypes.wintypes as w, struct, time
    G = {
        'hl2': dict(client=r'hl2_complete\bin\client.dll', engine=r'half-life 2\bin\engine.dll', ang=0x491bac,
                    glob=0x478228, elist=0x47852c, bits=12, org=0x334, vel=0x12c, eye=0xec, on=0x1060, h=0x148c),
        'bm': dict(client=r'bms\bin\client.dll', engine=r'black mesa\bin\engine.dll', ang=0x4b89f0,
                   glob=0x553a00, elist=0x553d08, bits=13, org=0x33c, vel=0xf8, eye=0xf4, on=0x1250, h=0x1704, weapon=0xfa4,
                   server=r'bms\bin\server.dll', selist=0x7bdd48, health=0xe4),
    }[game]
    k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    psapi = ctypes.WinDLL('psapi', use_last_error=True)
    k32.OpenProcess.restype = ctypes.c_void_p
    h = k32.OpenProcess(0x0400 | 0x0010, False, pid)  # query + read only
    if not h:
        sys.exit('could not open the game process')
    h = ctypes.c_void_p(h)
    mods = (ctypes.c_void_p * 4096)(); n = w.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(n), 3)
    cl = en = pl = sv = None
    for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
        low = name.value.lower()
        if low.endswith(G['client']): cl = m
        if low.endswith(G['engine']): en = m
        if low.endswith('hl2aim.dll'): pl = (m, name.value)
        if game == 'bm' and low.endswith(G['server']): sv = m
    if not (cl and en):
        sys.exit('game modules not found')
    state_at = None
    if game == 'bm':
        rva = plugin_state.export_rva(pl[1]) if pl else None
        if rva is None:
            sys.exit('plugin v0.4 or later is not loaded')
        state_at = pl[0] + rva
    got = ctypes.c_size_t()

    def rd(a, fmt):
        size = struct.calcsize(fmt)
        buf = ctypes.create_string_buffer(size)
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(a), buf, size, ctypes.byref(got)) or got.value != size:
            raise OSError
        return struct.unpack(fmt, buf.raw)

    class GP(ctypes.Structure):
        _fields_ = [('b', ctypes.c_ushort), ('lt', ctypes.c_ubyte), ('rt', ctypes.c_ubyte), ('lx', ctypes.c_short),
                    ('ly', ctypes.c_short), ('rx', ctypes.c_short), ('ry', ctypes.c_short)]

    class ST(ctypes.Structure):
        _fields_ = [('pkt', ctypes.c_uint), ('gp', GP)]

    xi, state = ctypes.windll.xinput1_4, ST()
    pad = next((i for i in range(4) if xi.XInputGetState(i, ctypes.byref(state)) == 0), None)
    if pad is None:
        sys.exit('no controller found through XInput; the stick position is required')

    shots = {'rows': []}
    health = []  # Black Mesa: (time, entity index, health) whenever the current target's health changes

    def class_name(entity):
        table, = rd(entity, '<I')
        info, = rd(rd(table - 4, '<I')[0] + 12, '<I')
        return struct.pack('<40B', *rd(info + 8, '<40B')).split(b'\0')[0].decode('ascii', 'replace')[4:].strip('@')

    def watch(t, p, lst, raw):
        """Weapon in hand and the game's current target, with its health on the server."""
        wh, = rd(p + G['weapon'], '<I')
        ent = rd(lst + (wh & 0x1fff) * 16 + 4, '<I')[0] if wh != 0xFFFFFFFF else 0
        index = raw & 0x1fff if raw != 0xFFFFFFFF else -1
        if index >= 0:
            shots['last'] = index
        if shots.get('last') is not None:  # keep watching the last target, so a killing shot is seen
            e, = rd(rd(sv + G['selist'], '<I')[0] + shots['last'] * 16 + 4, '<I')
            hp = rd(e + G['health'], '<i')[0] if e else 0
            if not health or health[-1][1:] != (shots['last'], hp):
                health.append((t, shots['last'], hp))
        return class_name(ent) if ent else '', index

    def poll(t):
        g, = rd(cl + G['glob'], '<I')
        lst, = rd(cl + G['elist'], '<I')
        p, = rd(cl + 0x4a3a70, '<I') if game == 'hl2' else rd(lst + 16 + 4, '<I') if lst else (0,)
        if not (g and p and lst):
            return None
        realtime, frame = rd(g, '<fi')
        pitch, yaw, _ = rd(en + G['ang'], '<3f')
        org, vel = rd(p + G['org'], '<3f'), rd(p + G['vel'], '<3f')
        eye, = rd(p + G['eye'], '<f')  # z of the view offset
        on, = rd(p + G['on'], '<B')
        hd, ax, ay, az = rd(p + G['h'], '<I3f')
        if game == 'hl2':
            flag, = rd(p + 0x149e, '<B')
        else:
            s = plugin_state.decode(struct.pack(plugin_state.LAYOUT, *rd(state_at, plugin_state.LAYOUT)))
            flag, ax, ay, az = s['gate'], s['ax'], s['ay'], s['az']
            try:
                weapon, index = watch(t, p, lst, hd)
            except (OSError, struct.error):  # e.g. between levels; keep the frame
                weapon, index = '?', -1
                shots['failed'] = shots.get('failed', 0) + 1
            if s['shots'] != shots.get('seen', s['shots']):
                shots['rows'].append([t] + [s[k] for k in plugin_state.NAMES[5:]] + [yaw, weapon, index])
            shots['seen'] = s['shots']
            if not flag:
                hd = 0xFFFFFFFF  # Black Mesa's own candidate, which HL2 wouldn't flag
        has, tgt = 0, (math.nan,) * 3
        if hd != 0xFFFFFFFF:
            ent, serial = rd(lst + (hd & ((1 << G['bits']) - 1)) * 16 + 4, '<II')
            if ent and serial == hd >> G['bits']:
                has, tgt = 1, rd(ent + G['org'], '<3f')
        if xi.XInputGetState(pad, ctypes.byref(state)) != 0:
            return None
        return [t, frame, realtime, pitch, yaw, state.gp.rx / 32767, state.gp.ry / 32767, *org, *vel, eye,
                flag, on, has, ax, ay, az, *tgt]

    winmm = ctypes.WinDLL('winmm')
    winmm.timeBeginPeriod(1)
    rows = {}
    try:
        t0 = time.perf_counter()
        while (t := time.perf_counter() - t0) < secs:
            try:
                r = poll(t)
            except OSError:
                r = None
            if r:
                rows[r[1]] = r  # last look at each frame
            time.sleep(0.001)
    finally:
        winmm.timeEndPeriod(1)
    if not rows:
        sys.exit('no data: is a level loaded?')
    with open(out, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(FIELDS)
        for r in rows.values():
            c.writerow([f'{v:.5f}' if isinstance(v, float) else v for v in r])
    span = max(rows) - min(rows) + 1
    print(f'{len(rows)} of {span} frames recorded -> {out}')
    if game == 'bm':
        path = out.rsplit('.csv', 1)[0] + '_shots.csv'
        with open(path, 'w', newline='') as f:
            c = csv.writer(f)
            c.writerow(['t'] + plugin_state.NAMES[5:] + ['viewYaw', 'weapon', 'target'])
            for r in shots['rows']:
                c.writerow([f'{v:.5f}' if isinstance(v, float) else v for v in r])
        with open(out.rsplit('.csv', 1)[0] + '_health.csv', 'w', newline='') as f:
            c = csv.writer(f)
            c.writerow(['t', 'target', 'health'])
            c.writerows([(f'{t:.5f}', i, hp) for t, i, hp in health])
        if shots.get('failed'):
            print(f'weapon/health reads failed {shots["failed"]} times')
        report_shots(path)


# ------------------------------------------------------------------------------------------------- analysis
def load(path):
    with open(path) as f:
        return [{k: v if k == 'weapon' else float(v) for k, v in r.items()} for r in csv.DictReader(f)]


def report_shots(path):
    """Checks each recorded shot against HL2's rule: bent if and only if it is a near miss inside the radius."""
    S = load(path)
    print(f'{path}: {len(S)} shots, {sum(int(s["onTarget"]) for s in S)} aimed straight at a target')
    wrong = 0
    for s in S:
        turned = math.hypot(s['firedPitch'] - s['aimedPitch'], wrap(s['firedYaw'] - s['aimedYaw']))
        near = bool(s['candidate']) and 0 <= s['miss'] <= s['radius']
        if s['onTarget'] or not s['candidate']:
            wrong += turned > 0.001
        elif not near:
            wrong += turned > 0.001
            print(f'  t={s["t"]:5.1f}  missed by {s["miss"]:4.0f} units (limit {s["radius"]:.0f}): not bent')
        else:
            print(f'  t={s["t"]:5.1f}  missed by {s["miss"]:4.0f} units (limit {s["radius"]:.0f}): bent {turned:.2f} deg')
    print('every shot follows the rule' if not wrong else f'{wrong} shots break the rule')
    return wrong


def samples(R):
    """(pull the formula gives, turn toward the aim point, speed, on target) per frame, both in degrees."""
    out, still, away = [], [], 0
    for i in range(4, len(R) - 1):
        a, b = R[i - 1], R[i]
        if any(R[j]['frame'] != R[j - 1]['frame'] + 1 for j in range(i - 3, i + 2)):
            continue
        if any(abs(r['rx']) > REST or abs(r['ry']) > REST for r in R[i - 4:i + 2]):
            continue
        dt, turn = b['realtime'] - a['realtime'], wrap(b['yaw'] - a['yaw'])
        if not 0 < dt < 0.1:
            continue
        if not (a['hasTarget'] and b['hasTarget'] and R[i + 1]['hasTarget']):
            if not a['hasTarget'] and not b['hasTarget'] and abs(turn) > 0.02:
                away += 1  # turning with no target and no stick: something else moved the view
            continue
        vel = (b['vx'], b['vy'], b['vz'])
        to_aim = (b['ax'] - b['x'], b['ay'] - b['y'], b['az'] - b['z'] - b['eye'])
        rate, left = pull_rate(a['pitch'], a['yaw'], vel, to_aim)
        # The camera runs before the player's position moves on, so also look at what was left from the old position:
        # right after the aim point is reset to the crosshair there is nothing to pull toward.
        _, before = pull_rate(a['pitch'], a['yaw'], vel, (b['ax'] - a['x'], b['ay'] - a['y'], b['az'] - a['z'] - a['eye']))
        speed = math.hypot(*vel)
        if speed < 15:
            still.append(abs(turn))
        elif rate > 1 and left * before > 0 and min(abs(left), abs(before)) > 3 * rate * dt + 0.02:  # far enough that the pull isn't cut short
            out.append((rate * dt, turn * math.copysign(1, left), speed, b['onTarget'], dt))
    return out, still, away


def analyze(paths):
    M, still, away = [], [], 0
    for p in paths:
        R = load(p)
        m, s, a = samples(R)
        M, still, away = M + m, still + s, away + a
        print(f'{p}: {len(R)} frames, target present in {sum(int(r["hasTarget"]) for r in R)}, usable {len(m)}')
    if away:
        print(f'WARNING: the view turned in {away} frames with no target and the stick at rest (mouse or stick drift?)')
    if still:
        print(f'standing still near the target: {len(still)} frames, largest turn {max(still):.3f} deg')
    if len(M) < 60:
        print('INCONCLUSIVE: too few frames of strafing next to a target with the right stick at rest.')
        print('If the view stayed locked on the target, strafe faster or closer: the pull can only be measured while it lags.')
        return None

    def times(m):
        return sum(p * t for p, t, *_ in m) / sum(p * p for p, *_ in m)

    k = times(M)
    # Uncertainty from blocks of 15 frames, since neighbouring frames aren't independent.
    blocks = [times(M[i:i + 15]) for i in range(0, len(M) - 14, 15)]
    err = 2 * st.stdev(blocks) / math.sqrt(len(blocks)) if len(blocks) > 1 else math.inf
    print('\nspeed        frames   formula deg/s   measured deg/s   times')
    for lo, hi in ((15, 60), (60, 100), (100, 150), (150, 400)):
        m = [x for x in M if lo <= x[2] < hi]
        if len(m) >= 15:
            T = sum(x[4] for x in m)
            print(f'{lo:3d}-{hi:3d}  {len(m):10d}  {sum(x[0] for x in m) / T:14.2f}  {sum(x[1] for x in m) / T:15.2f}  {times(m):6.2f}')
    print(f'\nall frames: measured pull = {k:.2f} x the formula (+/- {err:.2f})')
    if err > 0.25:
        print('INCONCLUSIVE: too noisy. Record more.')
        return None
    if abs(k - 1) <= 0.15:
        print('RESULT: the pull counts once per frame, 9 deg/s at most')
        return 'once'
    if 1.75 <= k <= 2.35:
        print('RESULT: the pull counts on both calls, about 18 deg/s at most')
        return 'twice'
    print('NEITHER once nor twice fits. Do not pick one; look at the table.')
    return 'neither'


if __name__ == '__main__':
    if len(sys.argv) == 6 and sys.argv[1] == 'record' and sys.argv[3] in ('hl2', 'bm'):
        record(int(sys.argv[2]), sys.argv[3], float(sys.argv[4]), sys.argv[5])
        analyze([sys.argv[5]])
    elif len(sys.argv) >= 3 and sys.argv[1] == 'analyze':
        analyze(sys.argv[2:])
    else:
        sys.exit(__doc__)
