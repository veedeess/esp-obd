#!/usr/bin/env python3
"""Replay a .rec's rpm through the strip's glide needle and count how often the lit LEDs change.

Usage: python3 -I stripflicker.py <file.rec> [brightness ...]
Mirrors band() in the firmware for the rev needle (tach width from the recording's settings):
  old = v33 and earlier (split by exact coverage, levels cut off)
  new = v34 (GLIDE_HOLD dead zone, 1/n-LED steps, levels rounded so they add up)
"changes" = frames where any needle LED level changed; "reversals" = changes that went back the
other way (what reads as flicker at a steady rpm); "total" = sum of needle levels (constant = no dimming).
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recparse import parse

NUM_LEDS, GLIDE_HOLD, FRAME_S = 80, 0.25, 0.016

def needle(L, w, n, mode, st):
    if mode == 'old':
        R, v = L + w, {}
        for j in range(math.floor(L), math.ceil(R)):
            a = min(R, j + 1) - max(L, j)
            if a > 0.004:
                v[j] = int(n * a)
        return v
    h = st.get('h')
    if h is None: h = L
    elif L > h + GLIDE_HOLD: h = L - GLIDE_HOLD
    elif L < h - GLIDE_HOLD: h = L + GLIDE_HOLD
    st['h'] = h
    Lq = round(h * n) / n; R = Lq + w; v = {}
    j = math.floor(Lq)
    while j < R:
        lv = round(min(R, j + 1) * n) - round(max(Lq, j) * n)
        if lv > 0: v[j] = lv
        j += 1
    return v

def main():
    h, cols, rows, frames = parse(sys.argv[1])
    cfg = json.loads(h['settings'])
    lo, hi, w = cfg['rpmLo'], cfg['rpmHi'], cfg.get('tachW', 1)
    bris = [int(x) for x in sys.argv[2:]] or sorted({cfg['briNight'], cfg['bri']})
    rp = [(t, d[0] << 8 | d[1]) for t, i, d in frames if i == 0x201 and 0 <= t < 40000]
    if len(rp) < 10: sys.exit('no rpm (0x201) in this recording')
    seq, j, t = [], 0, rp[0][0]                  # rpm as seen at each ~60 fps strip frame
    while t < rp[-1][0]:
        while j + 1 < len(rp) and rp[j + 1][0] <= t: j += 1
        seq.append(rp[j][1]); t += FRAME_S
    secs = len(seq) * FRAME_S
    print(f'{secs:.1f} s, rpm {min(r for _, r in rp)}-{max(r for _, r in rp)}, tach width {w}')
    for n in bris:
        for mode in ('old', 'new'):
            rpmS, st, prev, ch, rev, last, tot = 0, {}, None, 0, 0, 0, set()
            for r in seq:
                rpmS = rpmS + (r - rpmS) * 0.35 if rpmS > 0 else r
                p = min(max((rpmS - lo) * (NUM_LEDS - 1) / (hi - lo), 0), NUM_LEDS - 1)
                v = needle(p - (w - 1) / 2, w, n, mode, st)
                k = tuple(sorted(v.items())); tot.add(sum(v.values()))
                if prev is not None and k != prev:
                    ch += 1
                    c1 = sum(i * x for i, x in v.items()) / max(1, sum(v.values()))
                    c0 = sum(i * x for i, x in prev) / max(1, sum(x for _, x in prev))
                    d = 1 if c1 > c0 else -1
                    if last and d != last: rev += 1
                    last = d
                prev = k
            print(f'brightness {n:3d} {mode}: {ch / secs:5.1f} changes/s, {rev / secs:5.1f} reversals/s, '
                  f'total level {min(tot)}-{max(tot)} (full = {n * w})')

if __name__ == '__main__':
    main()
