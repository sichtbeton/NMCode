# Jam 4.0 test 1: the phrase-book idea, tried on one chord.
#
# Instead of calculating notes, the player strings together short pieces of keyboard playing that
# are written by hand, note by note. This test has 13 neo-soul pieces written over Cmaj9 (the home
# chord), moved to Eb for the example, and plays 32 bars at 80 BPM on that single chord.
#
# Every 8 bars follow a tension arc: calm (2 bars), building (2), peak (2), settling (2).
# Memory: each slot often brings back the piece it used in the arc before, with a small change
# (melody an octave up, the chords thinner, softer or louder), so ideas come back developed.
#
# Output: jam-4.0-test-1-neosoul.csv (ms, note, velocity, layer) and a .log of the choices.
# Render: python3 render2.py "jam-4.0-test-1-neosoul.csv=jam-4.0-test-1-neosoul.mp3"
import random, sys

# ---------------------------------------------------------------- the pieces
# One event: (step, length, notes, accent, hand). 16 steps = 1 bar. Notes are MIDI numbers over C
# (C3 = 48, C4 = 60, C5 = 72). Accent: 0 ghost, 1 soft, 2 normal, 3 strong. Length 0 = a grace
# note crushed into the next note. Hands: L = low left hand, R = right-hand chords, M = melody.
# Five shapes of the same home chord, each with a different top note, so the top keeps changing
C9 = [64, 67, 71, 74]          # E G B D, top D (the 9th)
C9e = [67, 71, 74, 76]         # G B D E, top E (the 3rd)
C9g = [71, 74, 76, 79]         # B D E G, top G (the 5th)
C9b = [62, 64, 67, 71]         # D E G B, top B (the 7th)
C69 = [62, 64, 67, 69]         # D E G A, top A (the 6th, a soft cluster)

PIECES = {
    # calm ----------------------------------------------------------------
    'inner line': dict(bars=2, mood='calm', ev=[    # the top stays, a middle voice walks B A G and back
        (0, 30, [48, 55], 2, 'L'),
        (0, 14, [64, 74], 2, 'R'), (0, 6, [71], 2, 'R'), (6, 6, [69], 1, 'R'), (12, 4, [67], 1, 'R'),
        (16, 14, [64, 74], 1, 'R'), (16, 6, [67], 1, 'R'), (22, 4, [69], 1, 'R'), (26, 6, [71], 2, 'R'),
    ]),
    'IV over I': dict(bars=2, mood='calm', ev=[     # C - F/C - C, the top rises D E G and falls to E
        (0, 30, [48], 2, 'L'),
        (0, 10, C9b, 2, 'R'),
        (10, 6, [65, 69, 72], 1, 'R'),
        (16, 8, [65, 69, 72, 79], 2, 'R'),
        (24, 8, [64, 69, 74, 76], 1, 'R'),
    ]),
    'space': dict(bars=2, mood='calm', ev=[         # two notes, one more arrives late, lots of air
        (0, 24, [48], 1, 'L'),
        (0, 24, [64, 71], 1, 'R'),
        (20, 10, [74], 1, 'R'),
    ]),
    # building --------------------------------------------------------------
    'sidestep': dict(bars=1, mood='build', ev=[     # slips up a half step on the "and" of 2, comes back
        (0, 16, [48], 2, 'L'),
        (0, 5, C9e, 3, 'R'), (6, 3, [68, 72, 75, 77], 2, 'R'), (10, 6, C9e, 2, 'R'), (14, 2, [74, 76], 0, 'R'),
    ]),
    'planing': dict(bars=2, mood='build', ev=[      # the same shape slides down, then in from above
        (0, 30, [48], 2, 'L'),
        (0, 5, C9g, 3, 'R'), (6, 4, [69, 72, 74, 77], 2, 'R'), (10, 5, [67, 70, 72, 75], 2, 'R'),
        (16, 5, [72, 75, 77, 80], 3, 'R'), (22, 10, C9g, 2, 'R'),
    ]),
    'blues call': dict(bars=1, mood='build', ev=[   # crushed 3rd, up to the 6th, down chromatically to the 9th
        (0, 16, [48], 2, 'L'),
        (0, 14, [55, 59, 64], 1, 'R'),
        (4, 0, [75], 2, 'M'), (4, 2, [76], 2, 'M'), (6, 2, [79], 2, 'M'), (8, 1, [81], 1, 'M'),
        (9, 1, [79], 1, 'M'), (10, 2, [76], 2, 'M'), (12, 1, [75], 1, 'M'), (13, 3, [74], 2, 'M'),
    ]),
    'answer': dict(bars=1, mood='build', ev=[       # chords answer the call: two short, one long, top B D E
        (2, 2, [62, 64, 67, 71], 2, 'R'), (6, 2, [62, 64, 67, 71], 0, 'R'), (10, 5, [64, 67, 69, 74], 3, 'R'),
        (14, 2, [67, 69, 72, 76], 1, 'R'),
    ]),
    'groove': dict(bars=1, mood='build', ev=[       # a syncopated figure with ghost notes, top D E D B
        (0, 16, [48], 2, 'L'),
        (0, 2, C9b, 3, 'R'), (3, 1, C9b, 0, 'R'), (6, 2, [64, 67, 69, 72], 2, 'R'),
        (8, 1, [62, 64, 67], 0, 'R'), (10, 3, C9, 3, 'R'), (14, 2, [67, 69, 72, 76], 2, 'R'),
    ]),
    'sixths': dict(bars=2, mood='build', ev=[       # a gospel melody in sixths over a soft chord
        (0, 30, [48, 55], 2, 'L'),
        (0, 8, [59, 64, 67], 1, 'R'),
        (8, 2, [67, 76], 2, 'M'), (10, 2, [69, 77], 1, 'M'), (12, 4, [71, 79], 2, 'M'),
        (16, 2, [72, 81], 3, 'M'), (18, 2, [71, 79], 1, 'M'), (20, 4, [67, 76], 2, 'M'),
        (24, 2, [65, 74], 1, 'M'), (26, 6, [67, 76], 2, 'M'),
    ]),
    # peak ------------------------------------------------------------------
    'run up': dict(bars=1, mood='peak', ev=[        # a pentatonic run into a high bright chord
        (0, 4, [48, 55], 2, 'L'),
        (0, 4, [59, 64, 67], 2, 'R'),
        (4, 1, [64], 1, 'M'), (5, 1, [67], 1, 'M'), (6, 1, [69], 1, 'M'), (7, 1, [72], 2, 'M'),
        (8, 1, [74], 2, 'M'), (9, 1, [76], 2, 'M'), (10, 1, [79], 2, 'M'), (11, 1, [81], 3, 'M'),
        (12, 4, [48], 3, 'L'), (12, 4, [74, 76, 79, 83], 3, 'R'),
    ]),
    'sparkle': dict(bars=2, mood='peak', ev=[       # the bright #11 (D over C) that resolves, then high up
        (0, 30, [48, 55], 3, 'L'),
        (0, 6, [64, 66, 69, 74], 3, 'R'), (6, 4, C9e, 2, 'R'),
        (10, 2, [66, 71, 76], 2, 'R'), (12, 4, [67, 71, 76], 2, 'R'),
        (16, 6, [74, 78, 81], 3, 'R'), (22, 10, [76, 79, 83], 2, 'R'),
    ]),
    # settling --------------------------------------------------------------
    'falling line': dict(bars=2, mood='settle', ev=[  # a low rolled chord, a slow line falls E D B A G
        (0, 30, [48, 55], 2, 'L'),
        (0, 16, [55, 59, 62, 64, 69], 1, 'R'),
        (8, 4, [76], 2, 'M'), (12, 4, [74], 1, 'M'), (16, 6, [71], 2, 'M'), (22, 2, [69], 1, 'M'), (24, 8, [67], 1, 'M'),
        (16, 14, [59, 62, 64], 0, 'R'),
    ]),
    'approach': dict(bars=1, mood='settle', ev=[    # home, then the shape a half step below leads back in
        (0, 12, [48], 2, 'L'),
        (0, 12, C69, 2, 'R'), (14, 2, [63, 66, 70, 73], 2, 'R'),
    ]),
}

# How each 2-bar slot can be filled: one 2-bar piece, or two 1-bar pieces
SLOT = {
    'calm':   [['inner line'], ['IV over I'], ['space']],
    'build':  [['planing'], ['sixths'], ['blues call', 'answer'], ['sidestep', 'groove'], ['groove', 'sidestep']],
    'peak':   [['sparkle'], ['groove', 'run up'], ['sidestep', 'run up']],
    'settle': [['falling line'], ['inner line'], ['answer', 'approach'], ['space']],
}
ORDER = ['calm', 'build', 'peak', 'settle']

# feel per mood: loudness, how slowly chords are rolled (ms per note), how long notes are held
FEEL = {
    'calm':   dict(vel=50, roll=28, legato=1.0, ring=60),
    'build':  dict(vel=60, roll=14, legato=0.92, ring=30),
    'peak':   dict(vel=72, roll=9, legato=0.85, ring=20),
    'settle': dict(vel=54, roll=24, legato=1.0, ring=60),
}
ACC = {0: -18, 1: -6, 2: 0, 3: 10}
LAYER = {'R': 0, 'L': 1, 'M': 3}

def vary(ev, how):
    out = []
    lows = {}
    for e in ev:                                  # lowest note of each chord, for 'thinner'
        if e[4] == 'R' and len(e[2]) >= 4: lows[id(e)] = min(e[2])
    for e in ev:
        st, ln, ns, acc, hand = e
        ns = list(ns)
        if how == 'melody up' and hand == 'M' and max(ns) <= 76: ns = [n + 12 for n in ns]
        if how == 'thinner' and id(e) in lows: ns = [n for n in ns if n != lows[id(e)]]
        if how == 'softer': acc = max(0, acc - 1)
        if how == 'louder': acc = min(3, acc + 1)
        if how == 'octave up' and hand in 'RM' and max(ns) <= 76: ns = [n + 12 for n in ns]
        out.append((st, ln, ns, acc, hand))
    return out

def main(seed=4, key=3, bpm=80, arcs=4, name='jam-4.0-test-1-neosoul'):
    rnd = random.Random(seed)
    step = 60000 / bpm / 4
    swing = 0.57
    notes = []                                    # (start ms, end ms, note, vel, layer)
    log = [f'{name}  neo-soul, one chord (Ebmaj9), {bpm} BPM, seed {seed}']
    prev = {}                                     # the arc before: what each slot played
    reused = {}
    last_choice = None
    bar = 0
    for arc in range(arcs):
        space_used = False
        for mood in ORDER:
            # memory: bring back last arc's choice for this slot (with a change) or pick a new one
            again_ok = mood in prev and not reused.get(mood) and prev[mood] != last_choice \
                and not (prev[mood] == ['space'] and space_used)
            if again_ok and rnd.random() < 0.5:
                choice, how = prev[mood], rnd.choice(['melody up', 'thinner', 'softer', 'louder', 'octave up'])
                form = 'again, ' + how
                reused[mood] = True
            else:
                # not the piece this slot had last time, nor the one just played; a quiet
                # 'space' at most once per 8 bars
                opts = [o for o in SLOT[mood] if o != prev.get(mood) and o != last_choice
                        and not (o == ['space'] and space_used)]
                choice, how, form = rnd.choice(opts), None, 'new'
                reused[mood] = False
            prev[mood] = choice
            last_choice = choice
            if choice == ['space']: space_used = True
            log.append(f'bar {bar:2d}  {mood:7s} {" + ".join(choice):24s} ({form})')
            f = FEEL[mood]
            for pname in choice:
                p = PIECES[pname]
                ev = vary(p['ev'], how) if how else p['ev']
                for st, ln, ns, acc, hand in ev:
                    s = bar * 16 + st
                    t = s * step + ((swing - 0.5) * 2 * step if s % 2 else 0)
                    t += {'R': 18, 'L': 10, 'M': 8}[hand] + rnd.randint(-4, 4)
                    order = sorted(ns)
                    for i, n in enumerate(order):
                        roll = i * (f['roll'] if hand != 'M' else 6)
                        v = f['vel'] + ACC[acc] + rnd.randint(-4, 4)
                        if hand == 'R' and n == order[-1] and len(order) > 1: v += 5     # the top note sings
                        if hand == 'M': v += 4
                        if ln == 0:                                                     # grace note
                            notes.append((t, t + 45, n + key, max(10, v - 12), LAYER[hand]))
                            continue
                        crushed = any(e2[0] == st and e2[1] == 0 and e2[4] == hand for e2 in ev)
                        t0 = t + roll + (35 if crushed else 0)
                        dur = max(60, ln * step * f['legato'] + f['ring'])
                        notes.append((t0, t0 + dur, n + key, max(10, min(127, int(v))), LAYER[hand]))
                bar += p['bars']
    # end: one last home chord, rolled slowly
    t = bar * 16 * step + 18
    for i, n in enumerate([48, 55]): notes.append((t + i * 10, t + 3000, n + key, 52, 1))
    for i, n in enumerate([62, 64, 67, 71, 76]): notes.append((t + 20 + i * 30, t + 3200, n + key, 50 + (5 if i == 4 else 0), 0))

    # the same key struck again before it was let go: let go just before
    notes.sort()
    last = {}
    for i, (t0, t1, n, v, L) in enumerate(notes):
        if n in last:
            j = last[n]
            if notes[j][1] > t0 - 5: notes[j] = (notes[j][0], max(notes[j][0] + 30, t0 - 5), *notes[j][2:])
        last[n] = i
    ev = []
    for t0, t1, n, v, L in notes:
        ev.append((int(t0), n, v, L)); ev.append((int(t1), n, 0, L))
    ev.sort(key=lambda e: (e[0], e[2] != 0))
    with open(name + '.csv', 'w') as fh:
        for t, n, v, L in ev: fh.write(f'{t},{n},{v},{L}\n')
    with open(name + '.log', 'w') as fh: fh.write('\n'.join(log) + '\n')
    print('\n'.join(log))
    print(f'{len(notes)} notes, {bar} bars')

if __name__ == '__main__':
    main(seed=int(sys.argv[1]) if len(sys.argv) > 1 else 7)
