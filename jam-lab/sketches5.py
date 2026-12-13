# Jam 5.0 test 1: three hand-written sketches, one per musical direction. The user picks the one
# that sounds alive; the player then gets built around that direction.
#
#   A  soul-jazz blues (F, 100 BPM, swung): intro, a riff tune over a 12-bar blues, a solo chorus
#      that builds to a climax, an ending that comes back to the intro.
#   B  funk groove (E, 104 BPM, straight 16ths): starts thin, grows, stops dead, comes back, moves
#      up a key, ends on one hit.
#   C  moving harmony (Db, 72 BPM, laid back): a 4-bar melody played four times, each time over
#      new chords, building from soft to strong, then a quiet ending that slows down.
#
# Run: python3 sketches5.py   -> jam-5.0-test-1-A/B/C-*.csv, then render2.py makes the mp3s.
import random

DYN = {'pp': 32, 'p': 45, 'mp': 58, 'mf': 70, 'f': 84, 'ff': 100}
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
LAYER = {'R': 0, 'L': 1, 'M': 3}

def midi(name):
    acc = name[1:-1]
    return 12 * (int(name[-1]) + 1) + NOTE[name[0]] + acc.count('#') - acc.count('b')

def dyn(d):
    v = DYN[d.rstrip('+-')]
    return v + 6 * d.count('+') - 6 * d.count('-')

class Sketch:
    def __init__(self, name, bpm, swing, unit, feel, roll, legato, seed=1):
        self.name, self.bpm, self.swing, self.unit = name, bpm, swing, unit
        self.feel, self.roll, self.legato = feel, roll, legato    # ms per hand, ms per chord note, length factor
        self.tempo = []                                            # (from bar, bpm) changes
        self.notes = []
        self.rnd = random.Random(seed)

    def beat_ms(self, beat):
        bpm = self.bpm
        for b, t in self.tempo:
            if beat >= (b - 1) * 4: bpm = t
        return 60000 / bpm

    def time(self, beat):                      # beat counted from 0, tempo changes honoured
        t, b = 0.0, 0.0
        while b + 0.25 <= beat: t += 0.25 * self.beat_ms(b); b += 0.25
        return t + (beat - b) * self.beat_ms(b)

    def swung(self, beat):
        u = self.unit                          # 0.5 = swung 8ths, 0.25 = swung 16ths
        whole = (beat // (2 * u)) * 2 * u
        f = (beat - whole) / (2 * u)           # 0..1 inside a pair of notes
        f2 = f / 0.5 * self.swing if f <= 0.5 else self.swing + (f - 0.5) / 0.5 * (1 - self.swing)
        return whole + f2 * 2 * u

    def n(self, bar, pos, dur, notes, d, hand='R', shift=0):
        """bar 1.., pos = beat in the bar (1, 1.5, 2.75 ...), dur in beats, notes like 'Eb3 A3 D4'
        ('Ab4>A4' = grace note into A4), d = dynamic (pp..ff, + or - for a bit more or less)."""
        beat = (bar - 1) * 4 + (pos - 1)
        t = self.time(self.swung(beat)) + self.feel[hand] + self.rnd.uniform(-1, 1) * self.feel['wobble']
        length = max(40, dur * self.beat_ms(beat) * self.legato[hand])
        v0 = dyn(d)
        toks = notes.split()
        tops = [midi(x.split('>')[-1]) + shift for x in toks]
        top = max(tops)
        for i, tok in enumerate(sorted(toks, key=lambda x: midi(x.split('>')[-1]))):
            parts = tok.split('>')
            p = midi(parts[-1]) + shift
            ti = t + (i * self.roll[hand] if len(toks) > 1 else 0)
            v = v0 + self.rnd.randint(-4, 4) + (4 if p == top and len(toks) > 1 else 0)
            if len(parts) == 2:                    # crushed grace note
                self.notes.append((ti, ti + 45, midi(parts[0]) + shift, max(10, v - 14), LAYER[hand]))
                ti += 38
            self.notes.append((ti, ti + length, p, max(10, min(127, v)), LAYER[hand]))

    def s(self, bar, step, dur, notes, d, hand='R', shift=0):   # 16th-note steps 0..15
        self.n(bar, 1 + step / 4, dur / 4, notes, d, hand, shift)

    def write(self):
        ns = sorted(self.notes)
        last = {}
        for i, (t0, t1, p, v, L) in enumerate(ns):   # same key again before release: release first
            if p in last:
                j = last[p]
                if ns[j][1] > t0 - 5: ns[j] = (ns[j][0], max(ns[j][0] + 30, t0 - 5), *ns[j][2:])
            last[p] = i
        ev = []
        for t0, t1, p, v, L in ns:
            ev.append((int(t0 + 200), p, v, L)); ev.append((int(t1 + 200), p, 0, L))
        ev.sort(key=lambda e: (e[0], e[2] != 0))
        with open(self.name + '.csv', 'w') as f:
            for e in ev: f.write('%d,%d,%d,%d\n' % e)
        print(self.name, len(ns), 'notes, %.0f s' % (ev[-1][0] / 1000))


# =====================================================================================
# A: soul-jazz blues in F, 100 BPM, swung 8ths
# =====================================================================================
def sketch_a():
    k = Sketch('jam-5.0-test-1-A-soul-jazz-blues', 100, 0.64, 0.5,
               feel={'L': 8, 'R': 6, 'M': 0, 'wobble': 6}, roll={'L': 6, 'R': 10, 'M': 8},
               legato={'L': 0.8, 'R': 0.85, 'M': 0.92})
    n = k.n
    F7, Bb7, Cm7, Bdim, D7s9, Gm7, C7, C7b9 = 'Eb3 A3 D4', 'D3 Ab3 C4', 'Eb3 Bb3 D4', 'D3 F3 Ab3 B3', 'F#3 C4 F4', 'F3 A3 Bb3 D4', 'E3 Bb3 D4', 'E3 Bb3 Db4'
    # intro: gospel vamp, alone, soft and growing --------------------------------------
    n(1, 1, 2.5, 'F2 C3 Eb3', 'p', 'L'); n(1, 1, 1.5, 'A4 C5 Eb5 F5', 'p'); n(1, 2.5, 1, 'Bb4 D5 G5', 'p'); n(1, 3.5, 1.5, 'C5 F5 A5', 'p')
    n(2, 1, 2, 'F2 C3 Eb3', 'p', 'L'); n(2, 1, 1, 'A4 Eb5 G5', 'p')
    n(2, 2.5, .5, 'C5', 'mp', 'M'); n(2, 3, .5, 'D5', 'mp', 'M'); n(2, 3.5, .5, 'F5', 'mp', 'M'); n(2, 4, 1.5, 'Ab5>A5', 'mp', 'M')
    n(3, 1, 3, 'G2 F3 Bb3', 'mp', 'L'); n(3, 1, 1.5, 'F4 Bb4 D5', 'mp'); n(3, 2.5, .5, 'G4 C5 E5', 'mp-'); n(3, 3, 2, 'A4 D5 F5', 'mp')
    n(4, 1, 2, 'C3 Bb3 E4', 'mf', 'L'); n(4, 1, 1, 'Bb4 E5 A5', 'mf'); n(4, 2.5, .5, 'Bb4 E5 A5', 'mf-')
    n(4, 3, 2, 'C3 Bb3 E4', 'mf', 'L'); n(4, 3, 2, 'Bb4 Db5 E5 Ab5', 'mf')
    # chorus 1: the tune. A riff, the riff again over the IV chord, an answer (AAB) ---------
    def riff(bar, last, d='mf'):
        n(bar, 1.5, .5, 'C5', d, 'M'); n(bar, 2, .5, 'Eb5', d, 'M'); n(bar, 2.5, 1, 'F5', d + '+', 'M')
        n(bar, 3.5, .5, 'Eb5', d, 'M'); n(bar, 4, .5, 'C5', d, 'M'); n(bar, 4.5, .5, last, d, 'M')
    n(5, 1, .75, F7, 'mf', 'L'); n(5, 2.5, .5, F7, 'mp', 'L'); riff(5, 'Ab4>A4')
    n(6, 1, 1, 'F4', 'mf+', 'M'); n(6, 2.5, .5, Bb7, 'mf', 'L'); n(6, 3.5, .5, Bb7, 'mf+', 'L'); n(6, 4.5, .5, F7, 'mf', 'L')
    n(7, 1.5, .5, 'C5', 'mf', 'M'); n(7, 2, .5, 'Eb5', 'mf', 'M'); n(7, 2.5, 1.5, 'F5', 'mf+', 'M')
    n(7, 2.5, .5, F7, 'mp', 'L'); n(7, 4, .5, F7, 'mp-', 'L')
    n(8, 1, 1, Cm7, 'mp', 'L'); n(8, 2.5, .5, 'Bb4 Eb5 G5', 'mf'); n(8, 3, 1, F7, 'mp', 'L'); n(8, 4, .5, 'A4 Eb5 G5', 'mf')
    n(9, 1, .75, Bb7, 'mf', 'L'); n(9, 2.5, .5, Bb7, 'mp', 'L'); riff(9, 'Ab4')
    n(10, 1, 1, 'F4', 'mf+', 'M'); n(10, 2.5, .5, Bdim, 'mf', 'L'); n(10, 3.5, .5, Bdim, 'mf', 'L'); n(10, 4.5, .5, F7, 'mf', 'L')
    n(11, 1.5, .5, 'C5', 'mf', 'M'); n(11, 2, .5, 'Eb5', 'mf', 'M'); n(11, 2.5, 2, 'F5', 'mf+', 'M')
    n(11, 2.5, .5, F7, 'mp', 'L'); n(11, 4, .5, F7, 'mp', 'L')
    n(12, 1.5, .5, 'D3 A3', 'f', 'L'); n(12, 1.5, .5, 'F#4 C5 F5', 'f'); n(12, 2.5, 1, 'D3 A3', 'f', 'L'); n(12, 2.5, 1, 'F#4 C5 F5', 'f')
    n(13, 1, .5, 'D5', 'mf', 'M'); n(13, 1.5, .5, 'F5', 'mf', 'M'); n(13, 2, 1, 'G5', 'mf+', 'M'); n(13, 3, .5, 'F5', 'mf', 'M')
    n(13, 3.5, .5, 'D5', 'mf', 'M'); n(13, 4, 1, 'Bb4', 'mf', 'M'); n(13, 1, .75, Gm7, 'mf', 'L'); n(13, 2.5, .5, Gm7, 'mp', 'L')
    n(14, 1.5, .5, 'Bb4', 'mf', 'M'); n(14, 2, .5, 'C5', 'mf', 'M'); n(14, 2.5, .5, 'Db5', 'mf', 'M'); n(14, 3, 1, 'E5', 'mf+', 'M')
    n(14, 4, .5, 'G5', 'mf', 'M'); n(14, 4.5, .5, 'Gb5', 'mf', 'M'); n(14, 1, .75, C7, 'mf', 'L'); n(14, 2.5, .5, C7b9, 'mf', 'L')
    n(15, 1, 1.5, 'F5', 'f', 'M'); n(15, 1, .75, F7, 'mf', 'L'); n(15, 3, .5, 'F#4 C5 E5', 'mf'); n(15, 4.5, .5, 'F4 Bb4 D5', 'mf')
    n(16, 2, .5, 'F4 Bb4 D5', 'mp'); n(16, 3, .5, 'Bb4 E5 A5', 'mf'); n(16, 3.5, .5, 'Bb4 E5 A5', 'mp-'); n(16, 4.5, .5, 'Bb4 Db5 E5 Ab5', 'mf')
    # chorus 2: the solo. Starts low and simple, climbs, hammers, runs to the top -----------
    n(17, 1.5, .5, 'F4', 'mp', 'M'); n(17, 2, 1, 'Ab4>A4', 'mp+', 'M'); n(17, 3, .5, 'C5', 'mp', 'M'); n(17, 3.5, .5, 'A4', 'mp', 'M'); n(17, 4, 1, 'F4', 'mp', 'M')
    n(17, 1, .75, F7, 'mp', 'L'); n(17, 2.5, .5, F7, 'p', 'L')
    for p, x in zip([1.5, 2, 2.5, 3.5, 4, 4.5], ['D5', 'F5', 'Ab5', 'G5', 'F5', 'D5']): n(18, p, 1 if p == 2.5 else .5, x, 'mf' if p == 2.5 else 'mp', 'M')
    n(18, 1, .75, Bb7, 'mp', 'L'); n(18, 3, .5, Bb7, 'p', 'L')
    for p, x in zip([1, 1.5, 2, 2.5], ['C5', 'B4', 'Bb4', 'Ab4']): n(19, p, .5, x, 'mf', 'M')
    n(19, 3, 1, 'F4', 'mf', 'M'); n(19, 4.5, .5, 'C5', 'mp', 'M')
    n(19, 1, .75, F7, 'mp', 'L'); n(19, 2.5, .5, F7, 'mp-', 'L'); n(19, 4, .5, F7, 'p', 'L')
    for p, x in zip([1, 1.5, 2, 2.5], ['Eb5', 'D5', 'C5', 'Bb4']): n(20, p, .5, x, 'mf', 'M')
    n(20, 3, 1, 'A4', 'mf', 'M'); n(20, 4, .5, 'C5', 'mf', 'M'); n(20, 4.5, .5, 'Eb5', 'mf', 'M')
    n(20, 1, .75, Cm7, 'mp', 'L'); n(20, 3, .75, F7, 'mp', 'L')
    n(21, 1, .5, 'D5', 'mf', 'M'); n(21, 1.5, .5, 'F5', 'mf', 'M'); n(21, 2, .5, 'Ab5', 'mf', 'M'); n(21, 2.5, 1.5, 'Bb5', 'f', 'M')
    n(21, 4, .5, 'Ab5', 'mf', 'M'); n(21, 4.5, .5, 'F5', 'mf', 'M')
    n(21, 1, .75, Bb7, 'mf', 'L'); n(21, 2.5, .5, Bb7, 'mp', 'L'); n(21, 4, .5, Bb7, 'mp', 'L')
    for p, x in zip([1, 1.5, 2], ['D5', 'F5', 'Ab5']): n(22, p, .5, x, 'mf', 'M')
    n(22, 2.5, 1, 'B5', 'f', 'M')
    for p, x in zip([3.5, 4, 4.5], ['Ab5', 'F5', 'D5']): n(22, p, .5, x, 'mf', 'M')
    n(22, 1, .75, Bdim, 'mf', 'L'); n(22, 2.5, .5, Bdim, 'mf-', 'L'); n(22, 4.5, .5, F7, 'mf', 'L')
    for p in [1, 1.5, 2, 2.5]: n(23, p, .5, 'C6', 'f+' if p in (1, 2.5) else 'f', 'M')      # the hammered note
    n(23, 3, 1, 'Ab5>A5', 'f', 'M'); n(23, 4, 1, 'F5', 'f', 'M')
    n(23, 2.5, .5, F7, 'mf', 'L'); n(23, 4, .5, F7, 'mf', 'L')
    for p, x in zip([1, 1.5, 2], ['F#5', 'A5', 'C6']): n(24, p, .5, x, 'f', 'M')
    n(24, 2.5, 1, 'F6', 'ff', 'M')
    for p, x in zip([3.5, 4, 4.5], ['C6', 'A5', 'F#5']): n(24, p, .5, x, 'f', 'M')
    n(24, 1, .75, D7s9, 'f', 'L'); n(24, 2.5, .5, D7s9, 'f', 'L'); n(24, 4, .5, D7s9, 'mf', 'L')
    for i, x in enumerate(['G4', 'Bb4', 'C5', 'D5', 'F5', 'G5', 'Bb5', 'C6']): n(25, 1 + i * .25, .25, x, 'f', 'M')   # the run
    n(25, 3, 1.5, 'D6', 'ff', 'M'); n(25, 4.5, .5, 'C6', 'f', 'M')
    n(25, 1, .75, Gm7, 'f', 'L'); n(25, 3, .75, Gm7, 'f', 'L')
    for p, x in zip([1, 1.5, 2, 2.5], ['Bb5', 'G5', 'E5', 'Db5']): n(26, p, .5, x, 'f', 'M')
    n(26, 3, 1, 'C5', 'f', 'M'); n(26, 4, .5, 'E5', 'f', 'M'); n(26, 4.5, .5, 'G5', 'f', 'M')
    n(26, 1, .75, C7, 'f', 'L'); n(26, 2.5, .5, C7b9, 'f', 'L'); n(26, 4.5, .5, F7, 'f', 'L')
    n(27, 1, 1, 'F5 F6', 'ff', 'M'); n(27, 2, .5, 'Eb5 Eb6', 'f', 'M'); n(27, 2.5, .5, 'C5 C6', 'f', 'M')
    n(27, 3, .5, 'F#4 C5 F5', 'ff'); n(27, 4, .5, 'F#4 C5 F5', 'f')
    n(27, 1, .75, F7, 'ff', 'L'); n(27, 3, .5, 'D3 A3', 'ff', 'L'); n(27, 4, .5, 'D3 A3', 'f', 'L')
    n(28, 1, .5, 'Bb4 D5 F5', 'f'); n(28, 1.5, .5, 'Bb4 D5 F5', 'mf'); n(28, 2.5, .5, 'Bb4 D5 G5', 'f')
    n(28, 3, .75, 'Bb4 E5 A5', 'f'); n(28, 4, 1, 'Bb4 Db5 E5 Ab5', 'ff')
    n(28, 1, .75, 'F3 Bb3 D4', 'f', 'L'); n(28, 3, .75, 'E3 Bb3', 'f', 'L'); n(28, 4, 1, 'C3 Bb3', 'ff', 'L')
    # ending: the intro comes back, then the blues ending ----------------------------------
    n(29, 1, 2, 'F2 C3 Eb3', 'f', 'L'); n(29, 1, 1.5, 'A4 C5 Eb5 F5', 'f'); n(29, 2.5, .5, 'Bb4 D5 G5', 'mf'); n(29, 3, 1.5, 'C5 F5 A5', 'f')
    n(30, 1, 2, 'Bb2 F3 Ab3', 'f', 'L'); n(30, 1, 1, 'Ab4 D5 F5', 'f')
    for p, x in zip([2.5, 3, 3.5, 4, 4.5], ['Ab5', 'F5', 'D5', 'Db5', 'C5']): n(30, p, .5, x, 'f', 'M')
    n(31, 1, 2, 'F2 C3 Eb3', 'mf', 'L'); n(31, 1, 2, 'A4 C5 F5', 'mf'); n(31, 3, 2, 'Gb2 Db3', 'mf', 'L'); n(31, 3, 2, 'Bb4 E5 Ab5', 'mf')
    k.roll['R'] = 40
    n(32, 1, 5, 'F2 C3 Eb3', 'mp', 'L'); n(32, 1, 5, 'Eb4 A4 D5 G5', 'mp'); n(32, 2.5, .5, 'Ab5>A5', 'mp', 'M'); n(32, 3, 3, 'D6', 'mp', 'M')
    k.write()

# =====================================================================================
# B: funk groove in E, 104 BPM, straight 16ths
# =====================================================================================
def sketch_b():
    k = Sketch('jam-5.0-test-1-B-funk-groove', 104, 0.53, 0.25,
               feel={'L': -3, 'R': 2, 'M': 0, 'wobble': 3}, roll={'L': 2, 'R': 3, 'M': 3},
               legato={'L': 0.55, 'R': 0.5, 'M': 0.75})
    s = k.s
    KIND = {'a': '+', 'n': '', 'g': '--'}
    R1 = [(0, 'E3', 'a'), (2, 'E3', 'g'), (3, 'G3', 'n'), (6, 'A3', 'a'), (9, 'G3', 'n'), (11, 'E3', 'g'), (12, 'D3', 'a'), (14, 'E3', 'n')]
    R1b = [(0, 'E3', 'a'), (2, 'E3', 'g'), (3, 'G3', 'n'), (5, 'A3', 'n'), (6, 'Bb3>B3', 'a'), (8, 'A3', 'n'), (10, 'G3', 'n'),
           (11, 'E3', 'g'), (12, 'E3', 'n'), (14, 'D3', 'n'), (15, 'E3', 'g')]
    def riff(bar, r, d, shift=0, octave=False):
        for st, x, kd in r:
            s(bar, st, 1, x, d + KIND[kd], 'L', shift)
            if octave: s(bar, st, 1, x, d + KIND[kd] + '-', 'L', shift + 12)
    S0 = [(4, 'n'), (12, 'a')]
    S1 = [(2, 'a'), (3, 'g'), (7, 'n'), (10, 'a'), (14, 'n')]
    S2 = [(0, 'a'), (2, 'n'), (4, 'g'), (6, 'n'), (7, 'g'), (10, 'a'), (12, 'n'), (14, 'n'), (15, 'g')]
    S8 = [(x, 'a' if x % 4 == 0 else 'n') for x in range(0, 16, 2)]
    def stabs(bar, pat, chord, d, shift=0):
        for st, kd in pat: s(bar, st, 1, chord, d + KIND[kd], 'R', shift)
    def line(bar, ln, d, shift=0):
        for st, ln_, x, kd in ln: s(bar, st, ln_, x, d + KIND[kd], 'M', shift)
    E9, E7s9, A13 = 'G#4 D5 F#5', 'G#4 D5 G5', 'G4 C#5 F#5 B5'
    L1 = [(2, 1, 'D5', 'n'), (3, 1, 'E5', 'n'), (4, 1, 'G5', 'n'), (6, 2, 'Bb5>B5', 'a'), (8, 1, 'A5', 'n'), (9, 1, 'G5', 'n'),
          (10, 2, 'E5', 'a'), (13, 1, 'D5', 'n'), (14, 2, 'E5', 'n')]
    L2 = [(0, 1, 'E5', 'n'), (1, 1, 'G5', 'n'), (2, 1, 'A5', 'n'), (3, 1, 'Bb5>B5', 'n'), (4, 2, 'D6', 'a'), (6, 4, 'E6', 'a'),
          (12, 1, 'D6', 'n'), (13, 1, 'B5', 'n'), (14, 1, 'A5', 'n'), (15, 1, 'G5', 'n')]
    H1 = [(2, 1, 'B5', 'a'), (3, 1, 'A5', 'n'), (4, 1, 'G5', 'n'), (6, 2, 'E5', 'a'), (10, 1, 'G5', 'n'), (11, 1, 'E5', 'g'),
          (12, 1, 'D5', 'n'), (14, 2, 'E5', 'a')]
    H2 = [(2, 1, 'B5', 'a'), (3, 1, 'A5', 'n'), (4, 1, 'G5', 'n'), (5, 1, 'E5', 'n'), (6, 2, 'G5', 'a'), (8, 2, 'A5', 'n'),
          (11, 1, 'Bb5>B5', 'a'), (12, 2, 'D6', 'n'), (14, 2, 'E6', 'a')]
    # thin start: the riff alone, then a backbeat chord joins
    riff(1, R1, 'p'); riff(2, R1b, 'p')
    riff(3, R1, 'mp'); stabs(3, S0, E9, 'mp'); riff(4, R1b, 'mp'); stabs(4, S0, E9, 'mp')
    # the groove
    riff(5, R1, 'mf'); stabs(5, S1, E9, 'mf'); riff(6, R1b, 'mf'); stabs(6, S2, E7s9, 'mf')
    riff(7, R1, 'mf'); line(7, L1, 'mf'); riff(8, R1b, 'mf'); stabs(8, S2, E9, 'mf')
    riff(9, R1, 'mf', 5); stabs(9, S1, A13, 'mf'); riff(10, R1b, 'mf', 5); stabs(10, S2, A13, 'mf')
    riff(11, R1, 'f'); stabs(11, S1, E9, 'f'); riff(12, R1b, 'f'); line(12, L2, 'f')
    # build: every 8th, octaves underneath
    riff(13, R1, 'f', 0, True); stabs(13, S8, E7s9, 'f'); riff(14, R1b, 'f+', 0, True); stabs(14, S8, E7s9, 'f+')
    # the break: one hit, then nothing, then a pickup
    s(15, 0, 2, 'E2 E3 B3', 'ff', 'L'); s(15, 0, 2, E7s9, 'ff')
    for i, x in enumerate(['B3', 'D4', 'E4', 'G4', 'A4', 'B4']): s(16, 10 + i, 1, x, 'mf' if i < 3 else 'f', 'M')
    # back in, with a high answer every other bar
    riff(17, R1, 'f'); stabs(17, S1, E9, 'f'); riff(18, R1b, 'mf'); line(18, H1, 'f')
    riff(19, R1, 'f'); stabs(19, S1, E9, 'f'); riff(20, R1b, 'f'); line(20, H2, 'f')
    # up a key (F#)
    F9, F7s9, B13 = 'A#4 E5 G#5', 'A#4 E5 A5', 'A4 D#5 G#5'
    riff(21, R1, 'f', 2); stabs(21, S1, F9, 'f'); riff(22, R1b, 'f', 2); stabs(22, S2, F7s9, 'f')
    riff(23, R1, 'f', 7); stabs(23, S1, B13, 'f'); riff(24, R1b, 'f', 7); stabs(24, S2, B13, 'f+')
    riff(25, R1, 'f+', 2); line(25, L1, 'f+', 2); riff(26, R1b, 'ff', 2, True); stabs(26, S8, F7s9, 'ff')
    # ending: a run down in both hands, one last hit
    for i, x in enumerate(['F#5', 'E5', 'C#5', 'C5', 'B4', 'A4', 'F#4', 'E4']):
        s(27, i, 1, x, 'f', 'M'); s(27, i, 1, x, 'f-', 'L', -12)
    s(27, 14, 1, 'E4', 'mf', 'M')
    s(28, 0, 3, 'F#2 F#3 C#4', 'ff', 'L'); s(28, 0, 3, F7s9, 'ff')
    k.write()

# =====================================================================================
# C: moving harmony in Db, 72 BPM, laid back
# =====================================================================================
def sketch_c():
    k = Sketch('jam-5.0-test-1-C-moving-harmony', 72, 0.56, 0.25,
               feel={'L': 22, 'R': 16, 'M': 30, 'wobble': 8}, roll={'L': 18, 'R': 32, 'M': 12},
               legato={'L': 1.05, 'R': 1.05, 'M': 0.95})
    k.tempo = [(19, 62), (20, 52)]
    n = k.n
    def mel(bar, items, d, shift=0):
        for p, dur, x in items: n(bar, p, dur, x, d, 'M', shift)
    m1 = [(1, 1.5, 'F5'), (2.5, .5, 'Eb5'), (3, 1, 'Db5'), (4, 1, 'Ab4')]
    m2 = [(1, 2, 'Bb4'), (3, 1, 'C5'), (4, 1, 'Eb5')]
    m3 = [(1, 1, 'F5'), (2, .5, 'Gb5'), (2.5, .5, 'F5'), (3, 1, 'Eb5'), (4, 1, 'Db5')]
    # 1st time: simple chords, one per bar
    n(1, 1, 4, 'Db2 Ab2', 'p', 'L'); n(1, 1, 4, 'Ab3 C4 Eb4 F4', 'p'); mel(1, m1, 'mp')
    n(2, 1, 4, 'Gb2 Db3', 'p', 'L'); n(2, 1, 4, 'Db4 F4 Ab4', 'p'); mel(2, m2, 'mp')
    n(3, 1, 4, 'Bb2 F3', 'p', 'L'); n(3, 1, 4, 'Ab3 C4 Db4 F4', 'p'); mel(3, m3, 'mp')
    n(4, 1, 4, 'Ab2', 'p', 'L'); n(4, 1, 2, 'Eb3', 'p', 'L'); n(4, 1, 2, 'Db4 Gb4 Bb4', 'p'); n(4, 3, 2, 'Gb3 C4 F4', 'p')
    mel(4, [(1, 3, 'C5')], 'mp')
    # 2nd time: a new chord every two beats, small ornaments, a fill at the end
    n(5, 1, 2, 'Db2 Ab2', 'mp', 'L'); n(5, 1, 2, 'C4 F4 Ab4', 'mp'); n(5, 3, 2, 'Bb2 F3', 'mp', 'L'); n(5, 3, 2, 'C4 Db4 F4', 'mp')
    mel(5, [(1, 1.5, 'F5'), (2.5, .5, 'Eb5'), (3, .5, 'Db5'), (3.5, .25, 'Eb5'), (3.75, .25, 'Db5'), (4, 1, 'Ab4')], 'mf')
    n(6, 1, 2, 'Gb2 Db3', 'mp', 'L'); n(6, 1, 2, 'Db4 F4 Ab4', 'mp'); n(6, 3, 2, 'Ab2 Eb3', 'mp', 'L'); n(6, 3, 2, 'C4 Gb4 Bb4', 'mp')
    mel(6, [(1, 1.5, 'Bb4'), (2.5, .5, 'Ab4'), (3, 1, 'C5'), (4, 1, 'Eb5')], 'mf')
    n(7, 1, 2, 'F2 C3', 'mp', 'L'); n(7, 1, 2, 'Ab4 C5 Eb5', 'mp'); n(7, 3, 2, 'Bb2 F3', 'mp', 'L'); n(7, 3, 2, 'F4 Ab4 C5', 'mp')
    mel(7, m3, 'mf')
    n(8, 1, 2, 'Eb2 Bb2', 'mp', 'L'); n(8, 1, 2, 'Db4 Gb4 Ab4', 'mp'); n(8, 3, 2, 'Ab2', 'mf', 'L'); n(8, 3, 2, 'Eb4 Gb4 A4', 'mf')
    mel(8, [(1, 2, 'C5'), (3, .5, 'Db5'), (3.5, .5, 'Eb5'), (4, .5, 'F5'), (4.5, .5, 'Ab5')], 'mf')
    # 3rd time: surprising chords under the same melody (Db to E, a #9, a #11, a slip from D to Db)
    n(9, 1, 2, 'Db2 Ab2', 'mf', 'L'); n(9, 1, 2, 'Eb4 Ab4 C5', 'mf'); n(9, 3, 2, 'E2 B2', 'mf', 'L'); n(9, 3, 2, 'B3 E4 F#4', 'mf')
    mel(9, [(1, 1.5, 'F5'), (2.5, .5, 'Eb5'), (3, 1, 'C#5'), (4, 1, 'G#4')], 'mf+')
    n(10, 1, 2, 'Eb2 Bb2', 'mf', 'L'); n(10, 1, 2, 'Db4 F4 Gb4', 'mf'); n(10, 3, 2, 'F2 Eb3', 'mf', 'L'); n(10, 3, 2, 'A3 Eb4 Ab4', 'mf')
    mel(10, m2, 'mf+')
    n(11, 1, 4, 'Gb2 Db3', 'mf', 'L'); n(11, 1, 4, 'Bb3 C4 F4', 'mf'); mel(11, m3, 'f-')
    n(12, 1, 2, 'Eb2 Bb2', 'mf', 'L'); n(12, 1, 2, 'Db4 F4 Ab4', 'mf'); n(12, 3, 2, 'D2 A2', 'mf', 'L'); n(12, 3, 2, 'E4 F#4 G#4', 'mf')
    mel(12, [(1, 3.5, 'C5')], 'mf+')
    # 4th time: strong, the melody in octaves, chords change faster, a gospel run into the end
    k.roll['M'] = 6
    n(13, 1, 2, 'Db2 Ab2', 'f', 'L'); n(13, 3, 2, 'Bb2 F3', 'f', 'L')
    for p, dur, x in [(1, 1.5, 'F4 Ab4 F5'), (2.5, .5, 'Eb4 Ab4 Eb5'), (3, 1, 'Db4 F4 Db5'), (4, 1, 'Ab3 Db4 Ab4')]: n(13, p, dur, x, 'f', 'M')
    n(14, 1, 2, 'Gb2 Db3 F3', 'f', 'L'); n(14, 3, 2, 'Ab2 Gb3', 'f', 'L')
    for p, dur, x in [(1, 1.5, 'Bb3 F4 Bb4'), (2.5, .5, 'Ab3 Db4 Ab4'), (3, 1, 'C4 Gb4 C5'), (4, 1, 'Eb4 Gb4 Eb5')]: n(14, p, dur, x, 'f', 'M')
    n(15, 1, 2, 'Gb2 Db3', 'f', 'L'); n(15, 3, 2, 'Bb2 F3 Ab3', 'f', 'L')
    for p, dur, x in [(1, 1, 'F4 Bb4 F5'), (2, .5, 'Gb4 Bb4 Gb5'), (2.5, .5, 'F4 Bb4 F5'), (3, 1, 'Eb4 Ab4 Eb5'), (4, 1, 'Db4 F4 Db5')]: n(15, p, dur, x, 'f+', 'M')
    n(16, 1, 2, 'Eb2 Bb2 Db3', 'f', 'L'); n(16, 1, 2, 'C4 Gb4 C5', 'f', 'M')
    n(16, 3, 2, 'Ab2 Gb3', 'ff', 'L'); n(16, 3, .5, 'Eb4 A4 C5', 'ff')
    for i, x in enumerate(['A3', 'C4', 'Eb4', 'Gb4', 'A4', 'C5']): n(16, 3.5 + i * .25, .25, x, 'f', 'M')
    # ending: quiet, the melody's start once more, slowing down
    k.roll['R'] = 45; k.roll['M'] = 12
    n(17, 1, 4, 'Db2 Ab2', 'mf-', 'L'); n(17, 1, 4, 'Ab3 C4 Eb4', 'mp'); mel(17, [(1, 1.5, 'F5'), (2.5, .5, 'Eb5'), (3, 2, 'Db5')], 'mf-')
    n(18, 1, 4, 'Gb2 Db3', 'mp', 'L'); n(18, 1, 4, 'Bb3 C4 F4', 'mp'); mel(18, m2, 'mp')
    n(19, 1, 4, 'Ab2 Eb3', 'p', 'L'); n(19, 1, 4, 'Db4 Gb4 Bb4', 'p'); mel(19, [(1, 2, 'F5'), (3, 2, 'Eb5')], 'p')
    k.roll['R'] = 70
    n(20, 1, 6, 'Db2 Ab2', 'p', 'L'); n(20, 1, 6, 'F4 G4 C5', 'pp'); mel(20, [(1.5, 5, 'Eb5')], 'p')
    k.write()

if __name__ == '__main__':
    sketch_a(); sketch_b(); sketch_c()
