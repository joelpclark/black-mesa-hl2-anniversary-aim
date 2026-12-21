"""Whole-spin turn rates (regression over sustained full-stick stretches) plus fps per stretch.
usage: spinstats.py <csv> <min-rate-deg/s>"""
import csv, sys
r = list(csv.DictReader(open(sys.argv[1])))
lo = float(sys.argv[2])
t = [float(x['t']) for x in r]; y = [float(x['yaw_unwrapped']) for x in r]
fc = [int(x['framecount']) if x.get('framecount') else None for x in r]
runs, run, j = [], [], 0
for i in range(len(t)):
    while j < len(t) and t[j] - t[i] < 0.5:
        j += 1
    if j >= len(t):
        break
    if abs(y[j] - y[i]) / (t[j] - t[i]) >= lo:
        run.append(i)
    elif run:
        runs.append(run); run = []
if run:
    runs.append(run)
tot_w = tot_s = tot_f = 0
for run in runs:
    a, b = run[0], min(run[-1] + 32, len(t) - 1)
    d = t[b] - t[a]
    if d < 2:
        continue
    xs, ys = t[a:b], y[a:b]
    mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
    s = abs(sum((x - mx) * (v - my) for x, v in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs))
    fps = (fc[b] - fc[a]) / d if fc[a] is not None else float('nan')
    print(f'  start {t[a]:6.1f}s {d:4.1f}s  {abs(ys[-1]-ys[0]):5.0f} deg  {s:6.1f} deg/s  fps {fps:6.1f}')
    tot_w += d; tot_s += s * d; tot_f += fps * d
print(f'  time-weighted: {tot_s/tot_w:.1f} deg/s at {tot_f/tot_w:.1f} fps')
