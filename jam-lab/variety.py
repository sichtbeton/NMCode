# Top-line check: how much the top note of the chords moves, per 16 bars.
# For each chord (notes of layer 0 starting within 160 ms (rolled chords) of each other) the highest note is its top.
# Prints the number of different top notes, their range, and how often the most common one is used.
import sys, glob
from collections import Counter
NAMES = 'C Db D Eb E F Gb G Ab A Bb B'.split()
def nm(n): return NAMES[n % 12] + str(n // 12 - 1)
bpm_of = {}
for a in sys.argv[1:]:
    f, b = a.split('=') if '=' in a else (a, None)
    files = sorted(glob.glob(f))
    for fn in files:
        bpm = float(b) if b else (80 if 'neosoul' in fn or 'ns' in fn else 100)
        bar_ms = 4 * 60000 / bpm
        ons = [tuple(map(int, l.split(','))) for l in open(fn)]
        ons = [(t, n) for t, n, v, L in ons if v and L == 0]
        tops = []
        i = 0
        while i < len(ons):
            j = i; grp = []
            while j < len(ons) and ons[j][0] - ons[i][0] <= 160: grp.append(ons[j][1]); j += 1
            if len(grp) >= 2: tops.append((ons[i][0], max(grp)))
            i = j
        print(fn)
        blocks = {}
        for t, n in tops: blocks.setdefault(int(t // (bar_ms * 16)), []).append(n)
        for k in sorted(blocks):
            c = Counter(blocks[k]); top, cnt = c.most_common(1)[0]
            ns = blocks[k]
            print(f"  bars {k*16:3d}-{k*16+15:3d}: chords {len(ns):3d}  different tops {len(c):2d}  range {nm(min(ns))}-{nm(max(ns))}  most used {nm(top)} {100*cnt//len(ns)}%")
