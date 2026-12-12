"""Summarise txk --perf CSVs per 600-frame window: run / GPU wait / copy / present times, frames over 16.7 ms, new
   pictures (-1 = drawn on the GPU, not hashed).  python -I tools/txk_perfsum.py perf.csv [...]"""
import csv, sys
import numpy as np

for path in sys.argv[1:]:
    rows = list(csv.DictReader(open(path)))
    a = {k: np.array([float(r[k]) for r in rows]) for k in rows[0]}
    print(path)
    print('  frames      run mean/p95/max     gpu_wait mean/p95   copy mean   present mean   >16.7ms  new pictures')
    for s in range(0, len(rows), 600):
        sl = slice(s, s + 600)
        run, gw, cp, pr = a['run_ms'][sl], a['gpu_wait_ms'][sl], a['copy_ms'][sl], a['present_ms'][sl]
        tot = run + pr
        new = a['new'][sl].sum() if 'new' in a else -1
        print('  %5d-%5d  %5.2f %5.2f %6.2f     %5.2f %5.2f        %5.2f      %5.2f       %3d     %d of %d' % (
            s, s + len(run) - 1, run.mean(), np.percentile(run, 95), run.max(), gw.mean(), np.percentile(gw, 95),
            cp.mean(), pr.mean(), (tot > 16.7).sum(), new, len(run)))
    wall = a['wall_ms']
    print('  wall %.1f s for %d frames (%.1f fps)' % (wall[-1] / 1000, len(rows), len(rows) / (wall[-1] / 1000)))
