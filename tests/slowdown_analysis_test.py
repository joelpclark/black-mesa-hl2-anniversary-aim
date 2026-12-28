"""Checks tools/slowdown.py's analysis on simulated HL2 recordings where the right answer is known.
usage: python tests/slowdown_analysis_test.py
"""
import contextlib, csv, io, math, os, random, sys, tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import slowdown as S


def simulate(path, share, fps=60, jitter=0.05, sticks=(1.0, 0.75, 0.6), ignore=False, dist=171.0, seed=1):
    """Spin past a barrel at yaw 0, HL2 re-checking its target every 0.1 s."""
    rnd = random.Random(seed)
    curve = lambda s: 248.0 * ((s - 0.33) / 0.67) ** 1.5  # roughly the measured stick curve
    yaw, flag, next_gate, t, frame, rows = 90.0, 0, 0.0, 0.0, 1000, []
    for s in sticks:
        for _ in range(30 * fps):
            t += 1 / fps
            frame += 1
            if t >= next_gate:
                off = (yaw + 180) % 360 - 180
                flag, next_gate = int(abs(off) < 8.0), t + 0.1
            deg = curve(s) / fps * (1 + rnd.gauss(0, jitter))
            yaw = (yaw - (S.slowed(deg, dist, share) if flag and not ignore else deg)) % 360
            off = (yaw + 180) % 360 - 180
            rows.append([t, frame, t, 9.0, off, s + rnd.uniform(-.005, 0), 0.0, 0, flag, flag,
                         dist if flag else math.nan, off if flag else math.nan])
    with open(path, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(S.FIELDS)
        c.writerows(rows)


CASES = [
    ('one call carries the frame', dict(share=1.0), 'whole'),
    ('uneven 80/20 split', dict(share=0.8), 'split'),
    ('even split', dict(share=0.5), 'split'),
    ('even split, 30 fps: both halves still over the cutoff', dict(share=0.5, fps=30), None),
    ('144 fps cannot decide', dict(share=1.0, fps=144), None),
    ('no full stick cannot decide', dict(share=1.0, sticks=(0.75, 0.6)), None),
    ('flag has no effect at all', dict(share=1.0, ignore=True), 'neither'),
    ('full stick only: no control', dict(share=1.0, sticks=(1.0,)), None),
    ('noisy input, one call', dict(share=1.0, jitter=0.15), 'whole'),
    ('noisy input, even split', dict(share=0.5, jitter=0.15), 'split'),
]
bad = 0
with tempfile.TemporaryDirectory() as d:
    for name, kw, want in CASES:
        p = os.path.join(d, 'sim.csv')
        simulate(p, **kw)
        text = io.StringIO()
        with contextlib.redirect_stdout(text):
            got = S.analyze([p])
        ok = got == want
        bad += not ok
        print(f'{"PASS" if ok else "FAIL"}  {name}: {got}')
        if not ok:
            print(text.getvalue())


def simulate_bm(path, fps, effect=1.0, sticks=(1.0, 0.8, 0.7), seed=1, old=False):
    """The plugin at a given frame rate: slows by HL2's rule for a frame of that length."""
    rnd = random.Random(seed)
    yaw, gate, next_gate, t, frame, rows = 90.0, 0, 0.0, 0.0, 1000, []
    for s in sticks:
        for _ in range(25 * fps):
            dt = 1 / fps * (1 + rnd.uniform(-.1, .1))
            t += dt
            frame += 1
            off = (yaw + 180) % 360 - 180
            if t >= next_gate:
                gate, next_gate = int(abs(off) < 8.1), t + 0.1
            deg60 = 248.0 * ((s - 0.33) / 0.67) ** 1.5 / 60 * (1 + rnd.gauss(0, .05))
            k = 1.0 if not gate else S.factor(10 * deg60, 192) if old else S.frame_factor(deg60 * 60 * dt, dt, 192)
            yaw = (yaw - deg60 * dt * 60 * (1 - effect * (1 - k))) % 360
            off = (yaw + 180) % 360 - 180
            has, nan = int(abs(off) < 25), math.nan
            rows.append([t, frame, t, 9.0, off, s, 0.0, 0, has, has, 192.0 if has else nan, off if has else nan,
                         gate, 192 * math.sin(math.radians(abs(off))) if has else nan, abs(off) if has else nan])
    with open(path, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(S.BM_FIELDS)
        c.writerows(rows)


with tempfile.TemporaryDirectory() as d:
    hl2, bm = os.path.join(d, 'hl2.csv'), os.path.join(d, 'bm.csv')
    simulate(hl2, 1.0)
    for name, kw, want in [('Black Mesa at 60 fps matches', dict(fps=60), 'match'),
                           ('Black Mesa at 100 fps matches', dict(fps=100), 'match'),
                           ('Black Mesa at 144 fps matches', dict(fps=144), 'match'),
                           ("beta 1's fixed 60 fps rule is caught at 100 fps", dict(fps=100, old=True), 'differs'),
                           ('slowdown not applied is caught', dict(fps=100, effect=0.0), 'differs'),
                           ('slowdown at 70% strength is caught', dict(fps=100, effect=0.7), 'differs')]:
        simulate_bm(bm, **kw)
        text = io.StringIO()
        with contextlib.redirect_stdout(text):
            got = S.compare(bm, hl2)
        ok = got == want
        bad += not ok
        print(f'{"PASS" if ok else "FAIL"}  {name}: {got}')
        if not ok or '-v' in sys.argv:
            print(text.getvalue())
print('ALL TESTS PASS' if not bad else f'{bad} FAILED')
sys.exit(bad != 0)
