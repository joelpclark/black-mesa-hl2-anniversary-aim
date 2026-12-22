"""Checks tools/strafe.py's analysis on simulated HL2 recordings where the right answer is known.
usage: python tests/strafe_analysis_test.py
"""
import contextlib, csv, io, math, os, random, sys, tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import strafe as S


def simulate(path, times, secs=40, speed=120.0, dist=500.0, stick=0.0, drift=0.0, aim_error=0.0, seed=1):
    """Strafe left and right in front of a barrel at the origin, facing it (yaw 0), never touching the right stick."""
    rnd = random.Random(seed)
    y, vy, yaw, t, rows = -30.0, speed, 0.0, 0.0, []
    has, aim, gate = 0, (0.0, 0.0, 20.0), 0.0
    for frame in range(int(secs * 60)):
        dt = (1 + rnd.uniform(-.05, .05)) / 60
        t += dt
        if abs(y) > 60 and y * vy > 0:
            vy = -vy
        y += vy * dt
        v = vy * rnd.uniform(.97, 1.03) if frame % 600 > 60 else 0.0  # a standing pause every 10 s
        if not v:
            y -= vy * dt
        to = (dist, -y, 20.0 - 64.0)
        if t >= gate:  # server: target within 24 units of the crosshair ray, re-checked every 0.1 s
            f = S.forward(5.0, yaw)
            along = sum(a * b for a, b in zip(f, to))
            has, gate = int(math.sqrt(max(0, sum(a * a for a in to) - along ** 2)) < 24), t + 0.1
        if has:
            rate, left = S.pull_rate(5.0, yaw, (0.0, v, 0.0), to)
            step = min(abs(left), rate * times * dt)
            yaw += math.copysign(step, left)
        yaw += drift * dt
        if not has and frame % 40 == 0:
            yaw = math.degrees(math.atan2(to[1], to[0])) + rnd.uniform(-3, 3)  # player re-aims
        rows.append([t, frame, t, 5.0, yaw, stick, 0.0, -dist, y, 0.0, 0.0, v, 0.0, 64.0,
                     has, 0, has, aim_error, 0.0, 20.0, 0.0, 0.0, 0.0])
    with open(path, 'w', newline='') as f:
        c = csv.writer(f)
        c.writerow(S.FIELDS)
        c.writerows(rows)


CASES = [
    ('one call counts', dict(times=1.0), 'once'),
    ('one call, full speed at 6 m', dict(times=1.0, speed=190.0, dist=235.0), 'once'),
    ('both calls, full speed at 6 m', dict(times=2.05, speed=190.0, dist=235.0), 'twice'),
    ('both calls, view locked on: refuses', dict(times=2.05), None),
    ('one call, slow strafe', dict(times=1.0, speed=60.0), 'once'),
    ('both calls, close to the barrel', dict(times=2.0, dist=250.0), 'twice'),
    ('no pull at all', dict(times=0.0), 'neither'),
    ('half strength', dict(times=0.5), 'neither'),
    ('right stick held the whole time', dict(times=1.0, stick=0.8), None),
    ('barely any time near the barrel', dict(times=1.0, secs=2), None),
]
bad = 0
with tempfile.TemporaryDirectory() as d:
    for name, kw, want in CASES:
        for seed in (1, 2, 3):
            p = os.path.join(d, 'sim.csv')
            simulate(p, seed=seed, **kw)
            text = io.StringIO()
            with contextlib.redirect_stdout(text):
                got = S.analyze([p])
            if got != want:
                break
        ok = got == want
        bad += not ok
        print(f'{"PASS" if ok else "FAIL"}  {name}: {got}')
        if not ok or '-v' in sys.argv:
            print(text.getvalue())
print('ALL TESTS PASS' if not bad else f'{bad} FAILED')
sys.exit(bad != 0)
