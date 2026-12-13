# repeat6.py - does a take repeat itself? Compares every 4-bar window with every other window at
# least 16 bars away (note start times rounded to 16ths, plus pitch). Also prints, per 16 bars, how
# busy, loud and varied the playing is, and how often the top note of the chords is the same.
#   python3 repeat6.py take.csv bpm
import sys, collections, statistics

def load(csv):
    on = {}; notes = []
    for line in open(csv):
        t, n, v, L = [int(x) for x in line.strip().split(',')[:4]]
        if v > 0: on[(n, L)] = (t, v)
        elif (n, L) in on:
            t0, v0 = on.pop((n, L)); notes.append((t0, t - t0, n, v0, L))
    return sorted(notes)

def main(csv, bpm):
    notes = load(csv)
    step = 60000.0 / bpm / 4
    t0 = 200
    bars = int((notes[-1][0] - t0) / (16 * step)) + 1
    by_bar = collections.defaultdict(set)
    for t, d, n, v, L in notes:
        s = int(round((t - t0) / step))
        by_bar[s // 16].add((s % 16, n))
    W = 4
    win = []
    for i in range(bars - W + 1):
        w = set()
        for k in range(W):
            for st, n in by_bar[i + k]: w.add((k * 16 + st, n))
        win.append(w)
    worst = []
    for i in range(len(win)):
        best = (0, None)
        for j in range(len(win)):
            if abs(i - j) < 16 or not win[i] or not win[j]: continue
            sim = len(win[i] & win[j]) / float(len(win[i] | win[j]))
            if sim > best[0]: best = (sim, j)
        worst.append((best[0], i, best[1]))
    sims = [w[0] for w in worst]
    print('%s: %d bars, %d notes' % (csv, bars, len(notes)))
    print('  4-bar windows: most alike far-apart pair %.2f; mean best match %.2f; windows above 0.5: %d of %d' % (
        max(sims), statistics.mean(sims), sum(1 for s in sims if s > 0.5), len(sims)))
    for s, i, j in sorted(worst, reverse=True)[:3]:
        print('    bars %d-%d look like bars %d-%d (%.2f)' % (i + 1, i + W, j + 1, j + W, s))
    # chord top notes (right hand, notes starting together)
    tops = []
    grp = []
    for t, d, n, v, L in notes:
        if L != 0: continue
        if grp and t - grp[0][0] > 90:
            tops.append(max(g[2] for g in grp)); grp = []
        grp.append((t, d, n))
    if grp: tops.append(max(g[2] for g in grp))
    c = collections.Counter(tops)
    print('  chord top notes: %d different; most used %s %.0f%%' % (len(c), c.most_common(1)[0][0] if c else '-',
          100.0 * c.most_common(1)[0][1] / max(1, len(tops)) if c else 0))
    print('  per 16 bars: notes/bar  velocity mean / spread  length ms  lowest-highest  top-note share')
    for b0 in range(0, bars, 16):
        ns = [x for x in notes if b0 <= (x[0] - t0) / (16 * step) < b0 + 16]
        if not ns: continue
        vs = [x[3] for x in ns]
        tp = [x for x in tops]
        sec_tops = []
        grp = []
        for t, d, n, v, L in ns:
            if L != 0: continue
            if grp and t - grp[0] > 90: sec_tops.append(grp[1]); grp = []
            grp = [grp[0] if grp else t, max(n, grp[1]) if grp else n]
        cc = collections.Counter(sec_tops)
        share = 100.0 * cc.most_common(1)[0][1] / len(sec_tops) if sec_tops else 0
        nb = min(16, bars - b0)
        print('    bars %3d-%3d  %5.1f   %3.0f / %4.1f   %5.0f   %3d-%3d   %3.0f%%' % (
            b0 + 1, b0 + nb, len(ns) / float(nb), statistics.mean(vs), statistics.pstdev(vs),
            statistics.median([x[1] for x in ns]), min(x[2] for x in ns), max(x[2] for x in ns), share))

if __name__ == '__main__':
    main(sys.argv[1], float(sys.argv[2]))

# ---- rub check: long line notes that rub against the chord sounding under them
AVOID = {'maj': {1, 5}, 'min': {1, 4}, 'dom': {5, 11}, 'sus': {4, 11}, 'hdim': {4, 7, 11}, 'dim': {4, 7, 10}, 'alt': {5, 7, 11}}

def rubs(csv, bpm):
    import os
    ch = csv[:-4] + '.chords'
    if not os.path.exists(ch): return
    chords = [l.strip().split(',') for l in open(ch)]
    chords = [(int(a), int(b), int(c), d) for a, b, c, d in chords]
    step = 60000.0 / bpm / 4
    bad = []; total = 0
    for t, d, n, v, L in load(csv):
        if L not in (1, 2, 3) or d < 250: continue
        s = (t - 200) / step
        for a, b, r, q in chords:
            if a <= s + 0.5 < a + b:
                total += 1
                if (n - r) % 12 in AVOID[q]: bad.append((int(s // 16) + 1, n, q))
                break
    print('  long line and left-hand notes that rub: %d of %d (%.0f%%)%s' % (len(bad), total, 100.0 * len(bad) / max(1, total),
          '; bars ' + ' '.join(str(b[0]) for b in bad[:20]) if bad else ''))

if __name__ == '__main__':
    rubs(sys.argv[1], float(sys.argv[2]))
