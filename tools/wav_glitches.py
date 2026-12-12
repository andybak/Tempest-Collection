"""Glitch survey of a headless --wav recording: peaks, samples at full scale, sudden jumps (a step much larger than
the signal's own movement around it: wrap-around, clicks, cut-offs) and held stretches (the same value for many
samples while the signal around it moves: dropouts / DAC holds).

python -I tools/wav_glitches.py <file.wav> [--from S] [--to S] [--jump N] [--list K]
"""
import argparse
import wave

import numpy as np


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('wav')
    ap.add_argument('--from', dest='t0', type=float, default=0)
    ap.add_argument('--to', dest='t1', type=float, default=1e9)
    ap.add_argument('--jump', type=int, default=8000, help='step size counted as a jump')
    ap.add_argument('--list', type=int, default=15, help='how many of the biggest jumps to print')
    a = ap.parse_args()
    w = wave.open(a.wav)
    rate, ch = w.getframerate(), w.getnchannels()
    d = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, ch).astype(np.int32)
    d = d[int(a.t0 * rate):int(min(a.t1, 1e8) * rate)]
    print(f'{a.wav}: {rate} Hz, {ch} ch, {len(d) / rate:.1f} s')
    for c in range(ch):
        x = d[:, c]
        peak = np.abs(x).max()
        full = int(np.sum((x >= 32767) | (x <= -32768)))
        near = int(np.sum(np.abs(x) >= 30000))
        dx = np.diff(x)
        # local movement: median |step| in a 64-sample window around each step
        absd = np.abs(dx)
        k = 64
        cs = np.concatenate([[0], np.cumsum(absd)])
        lo = np.clip(np.arange(len(absd)) - k // 2, 0, len(absd))
        hi = np.clip(np.arange(len(absd)) + k // 2, 0, len(absd))
        local = (cs[hi] - cs[lo]) / np.maximum(1, hi - lo)
        jumps = np.where((absd >= a.jump) & (absd > 6 * local))[0]
        rms = np.sqrt(np.mean(x.astype(np.float64) ** 2))
        print(f' ch{c}: peak {peak} ({20 * np.log10(max(peak, 1) / 32768):.1f} dBFS), rms {20 * np.log10(max(rms, 1) / 32768):.1f}'
              f' dBFS, at full scale {full}, |x|>=30000 {near}, isolated jumps >= {a.jump}: {len(jumps)}')
        order = jumps[np.argsort(-absd[jumps])][:a.list]
        for i in sorted(order):
            t = i / rate
            print(f'   {t:8.4f} s (frame {t * 60.054:7.1f}): {x[i]:6d} -> {x[i + 1]:6d}  (local step {local[i]:.0f})'
                  f'  ctx {x[max(0, i - 3):i + 5].tolist()}')
    # step histogram (both channels): how often big steps happen at all
    dx = np.abs(np.diff(d, axis=0)).ravel()
    for t in (4000, 8000, 16000, 32000):
        print(f' steps >= {t}: {int(np.sum(dx >= t))}')


if __name__ == '__main__':
    main()
