"""Reactivity report: how visibly a scene answers each part of the music.

  python3 tools/reactivity.py <scene> [--style color] [--tracks DIR] [--bin build/us_render] [--seconds 50]

Renders the scene against the test tracks (tools/testaudio/gen_tracks.py makes them; field.f32 is optional)
with us_render --measure, then reports, per track:
  follow                 correlation of smoothed motion (frame change over ~0.5 s) with the music's smoothed
                         energy (level + onset). Positive = the scene moves more when the music does.
  kickL / snareL / hatL  windowed lift: mean motion 0.2–1.5 s after an isolated drum (none of the same drum in
                         the previous 1.0 s) / mean motion in the 1.0 s before it. >1 = the drum adds energy that
                         then carries; a one-frame pop barely counts. n/a with fewer than 3 isolated drums.
  jerk                   90th pct |second difference of frame change| / typical change: how spiky the motion is.
                         Lower is smoother.
  rLvl                   correlation of overall brightness with loudness (should be clearly positive on
                         ambient / arps: louder passages glow brighter, quiet ones sink).
  gapCalm                frame change in the last 1 s of the techno track's silence (46.9-47.9 s) / typical
                         (should be < 1).
  dMed                   typical per-frame change (0..255 luma); ~0.5-4 is alive without being frantic.
"""
import csv, os, subprocess, sys, argparse
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument('scene')
ap.add_argument('--style', default='color')
ap.add_argument('--tracks', default=os.environ.get('US_TRACKS', 'out/tracks'))
ap.add_argument('--bin', default='build/us_render')
ap.add_argument('--seconds', type=float, default=50)
ap.add_argument('--out', default='out/react')
ap.add_argument('--size', default='640x360')
ap.add_argument('--old', action='store_true', help='also print the round-5 kickX/snareX/hatX table')
a = ap.parse_args()

tracks = [t for t in ['breaks', 'hiphop', 'techno', 'ambient', 'arps', 'field']
          if os.path.exists(os.path.join(a.tracks, t + '.f32'))]
os.makedirs(a.out, exist_ok=True)
procs = []
for t in tracks:
    csvp = os.path.join(a.out, f'{a.scene}_{a.style}_{t}.csv')
    procs.append((t, csvp, subprocess.Popen(
        [a.bin, '--scene', a.scene, '--style', a.style, '--audio', os.path.join(a.tracks, t + '.f32'),
         '--start', '8', '--seconds', str(a.seconds), '--size', a.size, '--every', '1000000',
         '--out', os.path.join(a.out, 'frames'), '--measure', csvp], stdout=subprocess.DEVNULL)))
for t, csvp, p in procs:
    p.wait()


def load(p):
    rows = list(csv.DictReader(open(p)))
    return {k: np.array([float(r[k]) for r in rows]) for k in rows[0]}


def corr(x, y):
    return float(np.corrcoef(x, y)[0, 1]) if x.std() > 1e-9 and y.std() > 1e-9 else 0.0


def resp(delta, hit):
    idx = np.where(hit > 0)[0]
    if len(idx) < 3:
        return float('nan')
    w = np.concatenate([idx + k for k in range(3)])
    w = w[w < len(delta)]
    return float(delta[w].mean() / (np.median(delta) + 0.05))


def sm(x, n):
    n = max(1, int(n))
    return np.convolve(x, np.ones(n) / n, mode='same')


def lift(t, delta, hit):
    idx = np.where(hit > 0)[0]
    fps = 1.0 / max(1e-6, float(np.median(np.diff(t))))
    vals, last = [], -1e9
    for i in idx:
        if t[i] - last >= 1.0:
            a0, a1 = i + int(0.2 * fps), i + int(1.5 * fps)
            b0 = i - int(1.0 * fps)
            if b0 >= 0 and a1 <= len(delta):
                vals.append(delta[a0:a1].mean() / (delta[b0:i].mean() + 0.05))
        last = t[i]
    return float(np.mean(vals)) if len(vals) >= 3 else float('nan')


def fmt(x):
    return '   n/a' if x != x else f"{x:6.2f}"


print(f"{a.scene} ({a.style})")
print(f"{'track':8s} {'follow':>6s} {'kickL':>6s} {'snareL':>6s} {'hatL':>6s} {'jerk':>6s} {'rLvl':>6s} {'gapCalm':>7s} {'dMed':>6s}")
for t, csvp, _ in procs:
    m = load(csvp)
    d, tt = m['delta'], m['t']
    fps = 1.0 / max(1e-6, float(np.median(np.diff(tt))))
    follow = corr(sm(d, 0.5 * fps), sm(m['level'] + 0.5 * m['onset'], 0.5 * fps))
    jerk = float(np.percentile(np.abs(np.diff(d, 2)), 90) / (np.median(d) + 0.05))
    gap = ''
    if t == 'techno':
        g = (tt > 46.9) & (tt < 47.9)
        gap = f"{d[g].mean() / (np.median(d) + 0.05):7.2f}" if g.any() else ''
    print(f"{t:8s} {follow:6.2f} {fmt(lift(tt, d, m['kick_hit']))} {fmt(lift(tt, d, m['snare_hit']))} "
          f"{fmt(lift(tt, d, m['hat_hit']))} {jerk:6.2f} {corr(m['luma'], m['level']):6.2f} {gap:>7s} {np.median(d):6.2f}")
if a.old:
    print(f"{'track':8s} {'kickX':>6s} {'snareX':>6s} {'hatX':>6s}")
    for t, csvp, _ in procs:
        m = load(csvp)
        d = m['delta']
        print(f"{t:8s} {resp(d, m['kick_hit']):6.2f} {resp(d, m['snare_hit']):6.2f} {resp(d, m['hat_hit']):6.2f}")
