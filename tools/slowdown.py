"""Measure aim-assist slowdown: one row per rendered frame with stick, view angles and the target flag together.

usage: slowdown.py record <pid> hl2|bm <seconds> <out.csv>     (read-only; also analyzes the recording)
       slowdown.py analyze <hl2.csv> [more.csv ...]            (HL2: does one camera call carry the frame?)
       slowdown.py compare <bm.csv> <hl2.csv>                  (Black Mesa with the plugin against HL2)

The question it answers: HL2 skips the slowdown when one camera call turns the view 3.5 deg or more, but it calls
its camera code from two places. If one call carries a whole frame's movement, full stick at 60 fps (~4.1 deg per
frame) is not slowed. If the movement is split between the calls, it is.

Method: frames without the flag give the unslowed turn speed for each stick position. Frames with the flag are
compared with that. Stand still while recording, because HL2 also pulls the view while strafing.
For Black Mesa the flag is the plugin's own on/off state, and
each frame is compared with the plugin's rule for a frame of that length (SlowdownForFrame in src/hl2_rules.h; builds up
to v0.6.0-beta.1 treated every frame as 1/60 s and will show as different above 70 fps). `miss` and `deflection` allow an independent check of
when that state should be on.
Offsets: see tools/aimgate.py and research/findings.md.
"""
import csv, hashlib, math, os, statistics as st, sys

import plugin_state

FIELDS = ['t', 'frame', 'realtime', 'pitch', 'yaw', 'stick_x', 'stick_y', 'onTarget', 'flag', 'hasTarget', 'dist', 'yawOffset']
BM_FIELDS = FIELDS + ['gate', 'miss', 'deflection']  # crosshair ray to the aim point: units, degrees
PLUGIN = {'23ea2978af490436d983f460a1f329785e5a2cab': 0x24a13}  # v0.2.0's sha1 -> g_gate RVA; later builds export it
HL2_SWEEP = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'research', 'measurements',
                         'slowdown_hl2_barrel_60fps.csv')

# HL2 stock Enhanced values (src/hl2_rules.h)
RANGE, DAMPEN, SPEED, DISTF = 35.0, 0.5, 0.35, 0.25


def factor(inp, dist):
    """HL2's slowdown for one camera call; inp = 10 x degrees moved by that call."""
    if inp >= RANGE:
        return 1.0
    return min(1.0, DAMPEN ** (1.0 + SPEED * inp / RANGE + DISTF * min(1.0, dist * dist / 9e6)))


def slowed(deg, dist, share):
    """Movement left after slowdown when one call carries `share` of the frame's movement and another the rest."""
    a, b = deg * share, deg * (1.0 - share)
    return a * factor(10 * a, dist) + b * factor(10 * b, dist)


def frame_factor(deg, dt, dist, largest=0.003, steps=15):
    """The plugin's rule for a whole frame (SlowdownForFrame): the average over HL2's leftovers of 0 to 3 ms."""
    shares = [min(1.0, (i + 0.5) / steps * largest / dt) for i in range(steps)]
    return sum(slowed(1.0, dist, s) if deg == 0 else slowed(deg, dist, s) / deg for s in shares) / steps


# ------------------------------------------------------------------------------------------------ recording
def record(pid, game, secs, out):
    import ctypes, ctypes.wintypes as w, struct, time
    G = {
        'hl2': dict(client=r'hl2_complete\bin\client.dll', engine=r'half-life 2\bin\engine.dll', ang=0x491bac,
                    glob=0x478228, player=0x4a3a70, elist=0x47852c, bits=12,
                    on=0x1060, h=0x148c, flag=0x149e, org=0x334),
        'bm': dict(client=r'bms\bin\client.dll', engine=r'black mesa\bin\engine.dll', ang=0x4b89f0,
                   glob=0x553a00, player=None, elist=0x553d08, bits=13,
                   on=0x1250, h=0x1704, flag=0x1714, org=0x33c, view=0xec, aim=0x1708),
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
    cl = en = pl = None
    for m in mods[: n.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 260)
        low = name.value.lower()
        if low.endswith(G['client']): cl = m
        if low.endswith(G['engine']): en = m
        if low.endswith('hl2aim.dll'): pl = (m, name.value)
    if not (cl and en):
        sys.exit('game modules not found')
    if game == 'bm':
        if not pl:
            sys.exit('the plugin is not loaded')
        rva = plugin_state.export_rva(pl[1])
        if rva is None:
            with open(pl[1], 'rb') as f:
                sha = hashlib.sha1(f.read()).hexdigest()
            if sha not in PLUGIN:
                sys.exit(f'unknown plugin build {sha}')
            gate_at = pl[0] + PLUGIN[sha]
        else:
            gate_at = pl[0] + rva + plugin_state.GATE

    got = ctypes.c_size_t()

    def rd(a, size):
        buf = ctypes.create_string_buffer(size)
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(a), buf, size, ctypes.byref(got)) or got.value != size:
            return None
        return buf.raw

    def u32(a):
        b = rd(a, 4)
        return struct.unpack('<I', b)[0] if b else 0

    class GP(ctypes.Structure):
        _fields_ = [('b', ctypes.c_ushort), ('lt', ctypes.c_ubyte), ('rt', ctypes.c_ubyte), ('lx', ctypes.c_short),
                    ('ly', ctypes.c_short), ('rx', ctypes.c_short), ('ry', ctypes.c_short)]

    class ST(ctypes.Structure):
        _fields_ = [('pkt', ctypes.c_uint), ('gp', GP)]

    xi = ctypes.windll.xinput1_4
    state = ST()
    pad = next((i for i in range(4) if xi.XInputGetState(i, ctypes.byref(state)) == 0), None)
    if pad is None:
        sys.exit('no controller found through XInput; the stick position is required')

    def poll(t):
        g = u32(cl + G['glob'])
        lst = u32(cl + G['elist'])
        p = u32(cl + G['player']) if G['player'] else (u32(lst + 16 + 4) if lst else 0)
        if not (g and lst and p):
            return None
        gb, ang, org = rd(g, 8), rd(en + G['ang'], 12), rd(p + G['org'], 12)
        on, flag, hd = rd(p + G['on'], 1), rd(p + G['flag'], 1), u32(p + G['h'])
        if None in (gb, ang, org, on, flag):
            return None
        realtime, frame = struct.unpack('<fi', gb)
        pitch, yaw, _ = struct.unpack('<3f', ang)
        dist = yoff = float('nan')
        has = 0
        if hd != 0xFFFFFFFF:
            e = lst + (hd & ((1 << G['bits']) - 1)) * 16
            ent = u32(e + 4)
            to = rd(ent + G['org'], 12) if ent and u32(e + 8) == hd >> G['bits'] else None
            if to:
                o, q = struct.unpack('<3f', org), struct.unpack('<3f', to)
                has, dist = 1, math.dist(o, q)
                yoff = (yaw - math.degrees(math.atan2(q[1] - o[1], q[0] - o[0])) + 180) % 360 - 180
        if xi.XInputGetState(pad, ctypes.byref(state)) != 0:
            return None
        row = [t, frame, realtime, pitch, yaw, state.gp.rx / 32767, state.gp.ry / 32767, on[0], flag[0], has, dist, yoff]
        if game == 'bm':
            gate, vo, aim = rd(gate_at, 1), rd(p + G['view'], 12), rd(p + G['aim'], 12)
            if None in (gate, vo, aim):
                return None
            miss = defl = float('nan')
            if has:
                d = [a - b - c for a, b, c in zip(struct.unpack('<3f', aim), o, struct.unpack('<3f', vo))]
                cp, sp, cy, sy = (f(math.radians(v)) for v in (pitch, yaw) for f in (math.cos, math.sin))
                along, size = d[0] * cp * cy + d[1] * cp * sy - d[2] * sp, math.hypot(*d)
                if size > 0.001:
                    miss = math.sqrt(max(0.0, size * size - along * along))
                    defl = math.degrees(math.acos(max(-1.0, min(1.0, along / size))))
            row += [gate[0], miss, defl]
        return row

    winmm = ctypes.WinDLL('winmm')
    winmm.timeBeginPeriod(1)  # 1 ms sleeps, so no 60 fps frame is missed
    rows, polls = {}, 0
    try:
        t0 = time.perf_counter()
        while (t := time.perf_counter() - t0) < secs:
            r = poll(t)
            if r:
                rows[r[1]] = r  # keep the last look at each frame: the camera has moved by then
                polls += 1
            time.sleep(0.001)
    finally:
        winmm.timeEndPeriod(1)
    if not rows:
        sys.exit('no data: is a level loaded?')
    with open(out, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(BM_FIELDS if game == 'bm' else FIELDS)
        for r in rows.values():
            c.writerow([f'{v:.5f}' if isinstance(v, float) else v for v in r])
    print(f'{len(rows)} frames from {polls} polls -> {out}')


# ------------------------------------------------------------------------------------------------- analysis
def load(path):
    with open(path) as f:
        return [{k: (float(v) if k not in ('frame', 'onTarget', 'flag', 'hasTarget', 'gate') else int(v)) for k, v in r.items()}
                for r in csv.DictReader(f)]


def moves(R):
    """(stick, degrees this frame, flag, distance, frame ms) for consecutive frames with a steady, held stick.
    Black Mesa: flag is the plugin's state, and degrees are per 1/60 s."""
    out = []
    bm = 'gate' in R[0]
    if bm:
        R = [dict(r, flag=r['gate']) for r in R]
    for i in range(6, len(R) - 1):
        a, b = R[i - 1], R[i]
        if b['frame'] != a['frame'] + 1 or R[i + 1]['frame'] != b['frame'] + 1:
            continue
        if R[i - 6]['frame'] != b['frame'] - 6:
            continue
        sx = [q['stick_x'] for q in R[i - 6:i + 1]]
        if abs(sx[-1]) < 0.4 or max(sx) - min(sx) > 0.04:
            continue
        if not (a['flag'] == b['flag'] == R[i + 1]['flag']):  # skip frames where the flag was changing
            continue
        if b['flag'] and not b['hasTarget']:
            continue
        deg = abs((b['yaw'] - a['yaw'] + 180) % 360 - 180)
        if bm:
            dt = b['realtime'] - a['realtime']
            if not 0 < dt <= 0.25:
                continue
            deg *= (1 / 60) / dt
        out.append((abs(b['stick_x']), deg, b['flag'], b['dist'], (b['t'] - a['t']) * 1000))
    return out


BANDS = [(0.4, 0.5), (0.5, 0.6), (0.6, 0.7), (0.7, 0.8), (0.8, 0.9), (0.9, 0.98), (0.98, 1.01)]


def analyze(paths):
    M = []
    for p in paths:
        R = load(p)
        m = moves(R)
        M += m
        print(f'{p}: {len(R)} frames, flag set in {sum(r["flag"] for r in R)}, usable {len(m)}')
    if not M:
        print('No usable frames: the stick was never held steady past 40%.')
        return None
    print(f'frame time: median {st.median(x[4] for x in M):.1f} ms\n')
    print('stick      free: frames  deg/frame  >=3.5   flagged: frames  deg/frame   kept   whole   split')
    pts, full = [], None
    for lo, hi in BANDS:
        free = [x for x in M if lo <= x[0] < hi and not x[2]]
        hit = [x for x in M if lo <= x[0] < hi and x[2]]
        if len(free) < 30 or len(hit) < 8:
            if free or hit:
                print(f'{lo*100:3.0f}-{min(hi,1)*100:3.0f}%  {len(free):8d}{"":31}{len(hit):8d}   (too few)')
            continue
        base, got, dist = st.fmean(x[1] for x in free), st.fmean(x[1] for x in hit), st.fmean(x[3] for x in hit)
        # Predict from the real spread of per-frame movement, not just its average.
        pred = lambda s, free=free, base=base, dist=dist: st.fmean(slowed(x[1], dist, s) for x in free) / base
        kept, se = got / base, st.stdev(x[1] for x in hit) / math.sqrt(len(hit)) / base
        over = sum(x[1] >= 3.5 for x in free) / len(free)
        print(f'{lo*100:3.0f}-{min(hi,1)*100:3.0f}%  {len(free):8d}  {base:9.2f}  {over:5.0%}  {len(hit):14d}  {got:9.2f}'
              f'  {kept:5.0%}  {pred(1.0):6.0%}  {pred(0.5):6.0%}')
        pts.append((pred, kept, max(se, 0.02)))
        if lo >= 0.98:
            full = (kept, pred)
    print('\nkept = share of normal turn speed left while flagged; whole / split = what each explanation predicts')
    if not pts:
        print('Not enough flagged frames to compare. Record more passes over the target.')
        return None
    share = min((s / 100 for s in range(50, 101)), key=lambda s: sum(((p(s) - k) / e) ** 2 for p, k, e in pts))
    print(f'best fit: the larger camera call carries {share:.0%} of each frame\'s movement')
    if full is None:
        print('INCONCLUSIVE: too few flagged frames at full stick, which is the deciding case.')
        return None
    kept, pred = full
    if abs(pred(1.0) - pred(0.5)) < 0.2:
        print('INCONCLUSIVE: whole and split predict nearly the same at full stick. HL2 has to run at 60 fps.')
        return None
    if len(pts) < 2:
        print('INCONCLUSIVE: needs passes at half to three-quarters stick too, to show the slowdown working at all.')
        return None
    if any(abs(k - p(share)) > 0.12 for p, k, _ in pts):
        print('NOTHING FITS every stick level, not even the best split. Do not pick one; look at the table.')
        return 'neither'
    if share >= 0.95:
        print("RESULT: one call carries the whole frame, so v0.2's cutoff is right")
        return 'whole'
    print(f"RESULT: the movement is split {share:.0%} / {1 - share:.0%} between two calls, so v0.2's cutoff needs changing")
    return 'split'


def compare(bm_path, hl2_path):
    """Black Mesa with the plugin, HL2's formula and HL2's own recording, per stick level."""
    R = load(bm_path)
    A, B = moves(R), moves(load(hl2_path))
    if not A:
        print('No usable frames: the stick was never held steady past 40%.')
        return None
    near = [bool(r['hasTarget'] and (r['onTarget'] or (r['miss'] <= 48 and r['deflection'] <= 8.11))) for r in R]
    # The state is refreshed every 0.1 s, so judge it only where HL2's rule has given one answer for longer than that.
    yes, no, since = [], [], 0
    for i in range(1, len(R)):
        if near[i] != near[i - 1]:
            since = i
        if R[i]['t'] - R[since]['t'] > 0.13:
            (yes if near[i] else no).append(R[i]['gate'])
    print(f'{bm_path}: {len(R)} frames, slowdown on in {sum(r["gate"] for r in R)}, usable {len(A)}, '
          f'median frame {st.median(x[4] for x in A):.1f} ms')
    if yes:
        print(f"on when HL2's rule (48 units) says on: {sum(yes) / len(yes):.1%} of {len(yes)} frames")
    if no:
        print(f"off when HL2's rule says off: {1 - sum(no) / len(no):.1%} of {len(no)} frames")
    print('\nstick     normal turn deg/s:  BM   HL2 | slowed frames:  BM   HL2 | speed kept:  BM  formula  HL2')
    n = bad = 0
    for lo, hi in BANDS:
        def pick(M, f):
            return [x for x in M if lo <= x[0] < hi and bool(x[2]) == f]
        free, hit, hfree, hhit = pick(A, False), pick(A, True), pick(B, False), pick(B, True)
        name = f'{lo*100:3.0f}-{min(hi, 1)*100:3.0f}%'
        if len(free) < 30 or len(hit) < 8:
            if free or hit:
                print(f'{name}   too few Black Mesa frames (normal {len(free)}, slowed {len(hit)})')
            continue
        base, dist = st.fmean(x[1] for x in free), st.fmean(x[3] for x in hit)
        kept = st.fmean(x[1] for x in hit) / base
        want = st.fmean(x[1] * frame_factor(x[1] * 60 * x[4] / 1000, x[4] / 1000, dist) for x in free) / base
        se = st.stdev(x[1] for x in hit) / math.sqrt(len(hit)) / base
        ok = abs(kept - want) <= max(0.06, 2.5 * se)
        n, bad = n + 1, bad + (not ok)
        hb = st.fmean(x[1] for x in hfree) if hfree else math.nan
        hk = f'{st.fmean(x[1] for x in hhit) / hb:4.0%}' if len(hfree) >= 30 and len(hhit) >= 8 else '   -'
        print(f'{name}  {base*60:22.0f}  {hb*60:4.0f} | {len(hit):18d}  {len(hhit):4d} | {kept:15.0%}  {want:7.0%}  {hk}'
              f'{"" if ok else "   <-- differs"}')
    if not n:
        print('\nINCONCLUSIVE: record more passes over the target.')
        return None
    print('\nRESULT: ' + ("the slowdown matches HL2's formula at every level measured" if not bad
                         else f"{bad} of {n} stick levels do not match HL2's formula"))
    return 'match' if not bad else 'differs'


if __name__ == '__main__':
    if len(sys.argv) == 6 and sys.argv[1] == 'record' and sys.argv[3] in ('hl2', 'bm'):
        record(int(sys.argv[2]), sys.argv[3], float(sys.argv[4]), sys.argv[5])
        if sys.argv[3] == 'hl2':
            analyze([sys.argv[5]])
        else:
            compare(sys.argv[5], HL2_SWEEP)
    elif len(sys.argv) >= 3 and sys.argv[1] == 'analyze':
        analyze(sys.argv[2:])
    elif len(sys.argv) == 4 and sys.argv[1] == 'compare':
        compare(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
