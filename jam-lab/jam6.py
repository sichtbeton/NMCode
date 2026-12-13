# jam6.py - Jam 6.0: a keys player that improvises from a compendium of neo-soul, soul-jazz,
# blues and gospel knowledge. Test-lab prototype in Python; tables and logic are kept simple so
# they can move to C++ on the ESP32 once the music is right.
#
# Knob   = the head, WHAT it plays: linear -> wild, in 5 steps (chord paths, colours, shapes,
#          lines and lead, tension, notes outside the key, surprises).
# Slider = the hands, HOW it plays it: monotone -> expressive (loudness and contrast, accents and
#          ghost notes, swells, sparse or busy rhythm, note length, timing, rolls).
# Three levels:
#   the arc    - sections of 4-16 bars: texture, high or low, chord pace, build / calm / break,
#                sometimes a key change (wild);
#   the phrase - 1-4 bars: a chord path from home and back, motifs stated, repeated, varied,
#                answered, recalled later; endings (fills, runs, slides, tremolo);
#   the hands  - voicings under a planned top note, rhythm cells, touch, timing.
# Freshness memory: everything used (textures, paths, cells, motifs, licks, top notes) gets less
# likely for a while, so a long take keeps changing. Chance picks ideas, never random notes.
#
# Controls (decided 2026-12-13): hold a chord pad to play (that chord is where it starts, then it
# wanders and comes back now and then); let go of all pads and it stops; pads 9-12 = surprise
# chord, turnaround, walk-up, fill; one MIDI channel; no sustain pedal.

import math, random

VERSION = '6.0'
NAMES = 'C Db D Eb E F Gb G Ab A Bb B'.split()
def nm(p): return NAMES[p % 12] + str(p // 12 - 1)
MAJOR = [0, 2, 4, 5, 7, 9, 11]
DIA_QUAL = ['maj', 'min', 'min', 'maj', 'dom', 'min', 'hdim']
L_R, L_L, L_C, L_M = 0, 1, 2, 3          # layers: right-hand chords, left hand, counter, melody

def clamp(x, a, b): return a if x < a else b if x > b else x

def wpick(rng, items):
    tot = sum(max(0.0, w) for _, w in items)
    if tot <= 0: return items[rng.randrange(len(items))][0]
    x = rng.random() * tot
    for it, w in items:
        x -= max(0.0, w)
        if x <= 0: return it
    return items[-1][0]

# ============================================================================ the compendium
# ---- chord colours: pitch classes above the root, per quality, in 5 levels (knob steps)
COLOURS = {
    'maj': [[[4, 7, 11], [0, 4, 7, 11]],
            [[4, 7, 11, 2], [4, 11, 2], [4, 9, 2], [11, 2, 4, 7]],
            [[4, 11, 2, 9], [4, 9, 2, 7], [11, 2, 4, 9], [2, 4, 7, 11]],
            [[4, 11, 2, 6], [4, 6, 9, 11, 2], [11, 2, 4, 6], [6, 9, 11, 4]],
            [[2, 6, 9, 11, 4], [4, 8, 11, 2], [6, 9, 11, 2], [11, 2, 6, 8]]],
    'min': [[[3, 7, 10], [0, 3, 7, 10]],
            [[3, 10, 2], [3, 7, 10, 2], [10, 2, 3, 7]],
            [[3, 10, 2, 5], [10, 2, 3, 5], [5, 10, 3, 7], [3, 5, 10, 2]],
            [[3, 10, 2, 5, 9], [2, 7, 0, 5, 9], [5, 10, 3, 9]],
            [[3, 11, 2, 5], [3, 10, 2, 5, 9], [2, 5, 10, 3, 8], [5, 10, 3, 8]]],
    'dom': [[[4, 10], [4, 7, 10], [0, 4, 10]],
            [[4, 10, 2], [4, 7, 10, 2], [10, 2, 4, 7]],
            [[4, 10, 2, 9], [10, 2, 4, 9], [4, 9, 10, 2]],
            [[4, 10, 2, 6, 9], [4, 10, 3], [4, 9, 10, 1], [10, 3, 4, 9]],
            [[4, 10, 1, 8], [4, 10, 3, 8], [10, 1, 4, 8], [4, 6, 10, 1]]],
    'sus': [[[5, 7, 10], [0, 5, 7, 10]],
            [[5, 10, 2], [10, 2, 5]],
            [[5, 10, 2, 9], [7, 10, 2, 5], [10, 2, 5, 9]],
            [[10, 2, 5, 7, 9], [5, 10, 2, 9]],
            [[5, 10, 1, 8], [5, 10, 2, 8]]],
    'hdim': [[[3, 6, 10]], [[3, 6, 10, 0], [3, 6, 10, 2]], [[3, 6, 10, 2], [10, 2, 3, 6]],
             [[3, 5, 6, 10], [6, 10, 2, 5]], [[3, 5, 6, 10, 2]]],
    'dim': [[[3, 6, 9]], [[0, 3, 6, 9]], [[3, 6, 9, 2], [0, 3, 6, 9]], [[3, 6, 9, 2], [3, 6, 9, 11]],
            [[3, 6, 9, 2, 11]]],
    'alt': [[[4, 10, 1]], [[4, 10, 1, 8]], [[4, 10, 1, 8], [4, 10, 3, 8]], [[4, 10, 3, 8], [10, 1, 4, 8]],
            [[4, 10, 1, 3, 8], [4, 6, 10, 1]]],
}
# chord tones for melodic targets, most important first (3rd, 7th, then colour)
TARGETS = {'maj': [4, 11, 7, 2, 0, 9], 'min': [3, 10, 7, 2, 5, 0], 'dom': [4, 10, 2, 7, 9, 0],
           'sus': [5, 10, 2, 7, 0, 9], 'hdim': [3, 6, 10, 0], 'dim': [3, 6, 9, 0], 'alt': [4, 10, 1, 8, 3]}
# scales for the notes between targets, by quality and how wild
SCALES = {'maj': ([0, 2, 4, 7, 9, 11], [0, 2, 4, 6, 7, 9, 11]),
          'min': ([0, 2, 3, 5, 7, 10], [0, 2, 3, 5, 7, 9, 11]),
          'dom': ([0, 2, 4, 7, 9, 10], [0, 1, 3, 4, 6, 8, 10]),
          'sus': ([0, 2, 5, 7, 9, 10], [0, 2, 5, 7, 9, 10]),
          'hdim': ([0, 2, 3, 5, 6, 8, 10], [0, 2, 3, 5, 6, 8, 10]),
          'dim': ([0, 2, 3, 5, 6, 8, 9, 11], [0, 2, 3, 5, 6, 8, 9, 11]),
          'alt': ([0, 1, 3, 4, 6, 8, 10], [0, 1, 3, 4, 6, 8, 10])}
BLUES = [0, 3, 5, 6, 7, 10]
FIFTH = {'maj': 7, 'min': 7, 'dom': 7, 'sus': 7, 'hdim': 6, 'dim': 6, 'alt': 10}   # left-hand partner of the root
TENTH = {'maj': 4, 'min': 3, 'dom': 4, 'sus': 5, 'hdim': 3, 'dim': 3, 'alt': 4}
MAJ_PENTA = [0, 2, 4, 7, 9]

# ---- chord paths: they start at home (H = the home chord's own quality) and come back.
# Each chord: (root above home, quality, beats at normal pace[, bass above home]).
# Level = the knob step from which a path may be used. Weights: neo-soul, soul-jazz.
P = []
def path(fam, lvl, name, ns, sj, chords): P.append(dict(fam=fam, lvl=lvl, name=name, w={'neosoul': ns, 'souljazz': sj}, ch=chords))
H = 'H'
# home is a major chord
path('maj', 0, 'stay', 3, 2, [(0, H, 16)])
path('maj', 0, 'I-IV', 3, 3, [(0, H, 4), (5, 'maj', 4), (0, H, 4), (5, 'maj', 4)])
path('maj', 0, 'I-ii', 3, 2, [(0, H, 4), (2, 'min', 4), (0, H, 4), (2, 'min', 4)])
path('maj', 0, 'quick IV', 2, 3, [(0, H, 3), (5, 'maj', 1, 0), (0, H, 4), (0, H, 3), (5, 'maj', 1, 0), (0, H, 4)])
path('maj', 1, 'I-vi-ii-V', 2, 4, [(0, H, 4), (9, 'min', 4), (2, 'min', 4), (7, 'dom', 4)])
path('maj', 1, 'I-iii-vi-IV', 4, 1, [(0, H, 4), (4, 'min', 4), (9, 'min', 4), (5, 'maj', 4)])
path('maj', 1, 'IV-iii-ii', 5, 1, [(0, H, 4), (5, 'maj', 4), (4, 'min', 4), (2, 'min', 4)])
path('maj', 1, 'ii-V-I', 2, 4, [(0, H, 4), (2, 'min', 4), (7, 'dom', 4), (0, H, 4)])
path('maj', 1, 'I-IV-ii-Vsus', 3, 2, [(0, H, 4), (5, 'maj', 4), (2, 'min', 4), (7, 'sus', 2), (7, 'dom', 2)])
path('maj', 1, '1-4 walk-up', 2, 3, [(0, H, 4), (0, H, 4, 4), (5, 'maj', 4), (6, 'dim', 2), (0, H, 2, 7)])
path('maj', 2, 'I-VI7-ii-V', 2, 5, [(0, H, 4), (9, 'dom', 4), (2, 'min', 4), (7, 'dom', 4)])
path('maj', 2, 'backdoor', 3, 3, [(0, H, 4), (5, 'min', 4), (10, 'dom', 4), (0, H, 4)])
path('maj', 2, 'minor plagal', 3, 3, [(0, H, 4), (5, 'maj', 4), (5, 'min', 4), (0, H, 4)])
path('maj', 2, 'borrowed', 3, 2, [(0, H, 4), (8, 'maj', 4), (10, 'dom', 4), (0, H, 4)])
path('maj', 2, 'passing dim', 2, 4, [(0, H, 4), (1, 'dim', 4), (2, 'min', 4), (7, 'dom', 4)])
path('maj', 2, 'gospel 7-3-6', 2, 4, [(0, H, 4), (11, 'hdim', 2), (4, 'alt', 2), (9, 'min', 4), (2, 'min', 2), (7, 'dom', 2)])
path('maj', 2, 'sus V', 3, 2, [(0, H, 4), (2, 'min', 4), (7, 'sus', 4), (7, 'dom', 4)])
path('maj', 3, 'tritone', 2, 4, [(0, H, 4), (2, 'min', 4), (1, 'dom', 4), (0, H, 4)])
path('maj', 3, 'chromatic down', 5, 2, [(0, H, 4), (3, 'min', 2), (2, 'min', 2), (1, 'dom', 4), (0, H, 4)])
path('maj', 3, 'mediants', 4, 1, [(0, H, 4), (3, 'maj', 4), (8, 'maj', 4), (1, 'maj', 4)])
path('maj', 3, 'chromatic dominants', 1, 4, [(0, H, 4), (9, 'dom', 4), (10, 'dom', 2), (11, 'dom', 2), (0, H, 4)])
path('maj', 3, 'iii-bIII-ii-bII', 3, 3, [(0, H, 4), (4, 'min', 2), (3, 'dom', 2), (2, 'min', 2), (1, 'dom', 2), (0, H, 4)])
path('maj', 4, 'side-slip', 3, 2, [(0, H, 4), (1, 'maj', 4), (0, H, 4), (11, 'maj', 2), (0, H, 2)])
path('maj', 4, 'thirds cycle', 2, 3, [(0, H, 2), (3, 'dom', 2), (8, 'maj', 2), (11, 'dom', 2), (4, 'maj', 2), (7, 'dom', 2), (0, H, 4)])
path('maj', 4, 'pedal', 4, 1, [(0, H, 4), (10, 'maj', 4, 0), (8, 'maj', 4, 0), (10, 'maj', 4, 0)])
path('maj', 4, 'altered chain', 1, 3, [(0, H, 4), (9, 'alt', 4), (2, 'alt', 2), (7, 'alt', 2), (0, H, 4)])
path('maj', 4, 'planing', 4, 1, [(0, H, 2), (2, H, 2), (3, H, 2), (5, H, 2), (3, H, 4), (0, H, 4)])
# home is a minor chord
path('min', 0, 'stay', 3, 2, [(0, H, 16)])
path('min', 0, 'i-iv', 3, 3, [(0, H, 4), (5, 'min', 4), (0, H, 4), (5, 'min', 4)])
path('min', 0, 'dorian vamp', 4, 3, [(0, H, 4), (5, 'dom', 4), (0, H, 4), (5, 'dom', 4)])
path('min', 1, 'i-iv-bVII-bIII', 3, 3, [(0, H, 4), (5, 'min', 4), (10, 'dom', 4), (3, 'maj', 4)])
path('min', 1, 'descent', 2, 3, [(0, H, 4), (10, 'maj', 4), (8, 'maj', 4), (7, 'dom', 4)])
path('min', 1, 'i-bVI-bVII', 3, 2, [(0, H, 4), (8, 'maj', 4), (10, 'dom', 4), (0, H, 4)])
path('min', 1, 'i-bIII-iv-v', 4, 1, [(0, H, 4), (3, 'maj', 4), (5, 'min', 4), (7, 'min', 4)])
path('min', 2, 'minor ii-V', 2, 4, [(0, H, 4), (2, 'hdim', 4), (7, 'alt', 4), (0, H, 4)])
path('min', 2, 'i-IV-bVII-bIII', 3, 3, [(0, H, 4), (5, 'dom', 4), (10, 'maj', 4), (3, 'maj', 4)])
path('min', 2, 'bVI-ii-V', 2, 3, [(0, H, 4), (8, 'maj', 4), (2, 'hdim', 2), (7, 'alt', 2), (0, H, 4)])
path('min', 2, 'to relative major', 3, 3, [(0, H, 4), (5, 'min', 2), (10, 'dom', 2), (3, 'maj', 4), (7, 'dom', 4)])
path('min', 3, 'minor tritone', 2, 3, [(0, H, 4), (2, 'hdim', 2), (1, 'dom', 2), (0, H, 4), (1, 'dom', 4)])
path('min', 3, 'planing down', 4, 1, [(0, H, 4), (10, 'min', 4), (8, 'min', 4), (7, 'dom', 4)])
path('min', 3, 'phrygian', 3, 2, [(0, H, 4), (1, 'maj', 4), (0, H, 4), (1, 'maj', 4)])
path('min', 4, 'side-slip', 3, 2, [(0, H, 4), (1, 'min', 4), (0, H, 4), (11, 'min', 2), (0, H, 2)])
path('min', 4, 'minor thirds', 2, 3, [(0, H, 4), (3, 'min', 4), (6, 'min', 4), (9, 'min', 4)])
path('min', 4, 'pedal', 4, 1, [(0, H, 4), (10, 'maj', 4, 0), (8, 'maj', 4, 0), (6, 'maj', 4, 0)])
path('min', 4, 'falling dominants', 2, 3, [(0, H, 2), (11, 'dom', 2), (10, 'min', 2), (9, 'dom', 2), (8, 'maj', 4), (7, 'alt', 4)])
# home is a dominant chord (blues, funk, soul vamps)
path('dom', 0, 'stay', 3, 2, [(0, H, 16)])
path('dom', 0, 'I7-IV7', 2, 4, [(0, H, 4), (5, 'dom', 4), (0, H, 4), (5, 'dom', 4)])
path('dom', 0, 'I7-sus', 3, 2, [(0, H, 4), (0, 'sus', 4), (0, H, 4), (0, 'sus', 4)])
path('dom', 1, 'blues four', 2, 4, [(0, H, 4), (5, 'dom', 4), (0, H, 4), (0, H, 4)])
path('dom', 1, 'blues end', 2, 4, [(0, H, 4), (5, 'dom', 4), (7, 'dom', 4), (5, 'dom', 4)])
path('dom', 1, 'IV-#IVdim', 2, 4, [(0, H, 4), (5, 'dom', 4), (6, 'dim', 4), (0, H, 4, 7)])
path('dom', 2, 'I7-VI7-ii-V', 2, 4, [(0, H, 4), (9, 'dom', 4), (2, 'min', 4), (7, 'dom', 4)])
path('dom', 2, 'IV-iv', 2, 3, [(0, H, 4), (5, 'dom', 4), (5, 'min', 2), (10, 'dom', 2), (0, H, 4)])
path('dom', 2, 'bVII7', 3, 3, [(0, H, 4), (10, 'dom', 4), (5, 'dom', 4), (0, H, 4)])
path('dom', 3, 'tritone turn', 2, 4, [(0, H, 4), (3, 'dom', 4), (8, 'dom', 4), (1, 'dom', 4)])
path('dom', 3, 'neighbours', 2, 3, [(0, H, 4), (1, 'dom', 2), (0, H, 2), (11, 'dom', 2), (0, H, 6)])
path('dom', 4, 'side-slip', 3, 2, [(0, H, 4), (1, 'dom', 4), (0, H, 4), (11, 'dom', 2), (0, H, 2)])
path('dom', 4, 'tritone cycle', 2, 3, [(0, H, 4), (6, 'alt', 4), (11, 'alt', 4), (4, 'alt', 4)])
# home is half-diminished (pad 7)
path('hdim', 0, 'stay', 3, 3, [(0, H, 16)])
path('hdim', 1, 'to the relative minor', 3, 3, [(0, H, 4), (5, 'alt', 4), (10, 'min', 8)])
path('hdim', 2, 'minor ii-V', 3, 3, [(0, H, 4), (5, 'alt', 4), (10, 'min', 4), (0, H, 4)])
for p in P: p['bars'] = sum(c[2] for c in p['ch']) / 4.0

# ---- comping rhythm cells, one bar of 16ths. X accent, x hit, g ghost, - hold, . silence
CELLS = {
    'neosoul': [('pad', 0.03, 'X---------------'), ('half', 0.15, 'X-------x-------'),
                ('lazy', 0.2, 'X------.....x-..'), ('lazy2', 0.22, 'X-----x-------..'),
                ('late', 0.25, '..X-----------x-'), ('push', 0.3, 'X-------..x-----'),
                ('dilla1', 0.45, 'X--x----x-----x-'), ('dilla2', 0.45, 'x-----X---x-x---'),
                ('float', 0.4, '...x--X----.x---'), ('offbeat', 0.55, '..x---x---x---x-'),
                ('stab', 0.62, 'X.....x...x..x..'), ('pocket', 0.7, 'X..x..x.x..x..x.'),
                ('busy1', 0.85, 'X.gx..x.g.x..xg.'), ('busy2', 0.9, 'x.x.g.X.x.g.xx.g')],
    'souljazz': [('pad', 0.03, 'X---------------'), ('half', 0.15, 'X-------x-------'),
                 ('charleston', 0.25, 'X.....x.........'), ('reverse', 0.3, '..x.....x.......'),
                 ('backbeat', 0.35, '....X.......X...'), ('gospel', 0.45, '....X.....x.X...'),
                 ('offbeats', 0.55, '..x...x...x...x.'), ('four', 0.5, 'x...x...x...x...'),
                 ('kelly', 0.65, 'X...x.x...x.x...'), ('answer', 0.4, 'X-----..x.x.....'),
                 ('shuffle', 0.85, 'X.x.x.x.X.x.x.x.'), ('drive', 0.9, 'X.x.g.x.X.g.x.x.')],
}

# ---- line rhythms (16th steps, 1 or 2 bars) with a busyness value
LINE_RHY = [
    ('long3', 0.1, [(0, 6), (6, 2), (8, 8)]), ('slow', 0.1, [(0, 4), (4, 4), (8, 8)]),
    ('two bars long', 0.12, [(4, 4), (8, 4), (12, 12), (28, 4)]),
    ('pickup', 0.2, [(10, 2), (12, 2), (14, 2)]), ('dotted', 0.25, [(0, 3), (3, 1), (4, 4), (8, 4), (12, 4)]),
    ('late', 0.3, [(6, 2), (8, 2), (10, 2), (12, 4)]), ('call', 0.3, [(2, 2), (4, 2), (6, 6)]),
    ('two bars answer', 0.28, [(0, 4), (4, 2), (6, 2), (8, 8), (24, 2), (26, 2), (28, 4)]),
    ('syncopated', 0.45, [(0, 3), (3, 3), (6, 2), (8, 3), (11, 5)]),
    ('turn', 0.45, [(0, 1), (1, 1), (2, 2), (4, 2), (6, 2), (8, 8)]),
    ('eighths', 0.5, [(0, 2), (2, 2), (4, 2), (6, 2), (8, 2), (10, 2), (12, 4)]),
    ('lilt', 0.55, [(0, 2), (2, 1), (3, 1), (4, 2), (6, 2), (8, 2), (10, 1), (11, 1), (12, 4)]),
    ('burst', 0.62, [(2, 1), (3, 1), (4, 1), (5, 1), (6, 2), (8, 4), (12, 2), (14, 2)]),
    ('funky', 0.75, [(0, 1), (2, 1), (3, 1), (6, 2), (8, 1), (10, 1), (11, 1), (14, 2)]),
    ('run', 0.85, [(i, 1) for i in range(8)] + [(8, 4), (12, 4)]),
]
CONTOURS = ['arch', 'fall', 'rise', 'valley', 'wave', 'hook', 'leap fall', 'zigzag']

# ---- licks: (step, length, semitones above the chord root[, 'g' = crushed grace note])
LICKS = {
    'souljazz': [
        ('blues fall', 'dom maj min', [(0, 2, 7), (2, 2, 6), (4, 2, 5), (6, 2, 3), (8, 6, 0)]),
        ('crushed third', 'dom maj', [(0, 1, 3, 'g'), (0, 4, 4), (4, 2, 0), (6, 2, -2), (8, 6, 0)]),
        ('gospel run up', 'dom maj', [(0, 1, -5), (1, 1, -3), (2, 1, 0), (3, 1, 2), (4, 4, 4)]),
        ('hammered fifth', 'dom maj min', [(0, 2, 7), (2, 2, 7), (4, 2, 7), (6, 2, 7), (8, 2, 5), (10, 6, 3)]),
        ('enclosure', 'dom maj min sus', [(0, 2, 2), (2, 2, -1), (4, 6, 0)]),
        ('turnaround line', 'dom maj', [(0, 4, 12), (4, 4, 11), (8, 4, 10), (12, 4, 9)]),
        ('flat five', 'dom min', [(0, 2, 3), (2, 2, 5), (4, 2, 6), (6, 6, 7)]),
        ('pentatonic run', 'dom min', [(0, 1, 12), (1, 1, 10), (2, 1, 7), (3, 1, 5), (4, 1, 3), (5, 1, 0), (6, 2, -2), (8, 8, 0)]),
        ('sixth and back', 'dom maj', [(0, 2, 9), (2, 2, 7), (4, 2, 4), (6, 2, 2), (8, 4, 4), (12, 4, 0)]),
        ('bebop down', 'dom', [(0, 2, 14), (2, 2, 12), (4, 2, 11), (6, 2, 10), (8, 2, 9), (10, 2, 7), (12, 4, 4)]),
        ('minor blues cry', 'min dom', [(0, 4, 10), (4, 1, 11, 'g'), (4, 2, 12), (6, 2, 10), (8, 8, 7)]),
    ],
    'neosoul': [
        ('ninth fall', 'maj min dom sus', [(0, 3, 14), (3, 1, 12), (4, 2, 9), (6, 6, 7)]),
        ('sus float', 'dom sus maj', [(0, 4, 5), (4, 4, 4), (8, 8, 2)]),
        ('chromatic lean', 'maj min', [(2, 2, 1), (4, 6, 2), (10, 2, 4), (12, 4, 7)]),
        ('lazy pentatonic', 'maj dom', [(4, 2, 9), (6, 2, 7), (8, 4, 4), (12, 4, 2)]),
        ('minor ninth up', 'min', [(0, 2, 3), (2, 2, 7), (4, 2, 10), (6, 10, 14)]),
        ('grace ninth', 'maj min dom', [(0, 1, 13, 'g'), (0, 6, 14), (6, 2, 10), (8, 8, 7)]),
        ('fourths', 'min sus', [(0, 2, 5), (2, 2, 10), (4, 2, 15), (6, 10, 14)]),
        ('eleven to nine', 'min', [(0, 4, 17), (4, 4, 15), (8, 8, 14)]),
        ('soft blues', 'min dom', [(0, 2, 10), (2, 2, 7), (4, 1, 6), (5, 1, 5), (6, 10, 3)]),
        ('sixths sigh', 'maj', [(0, 4, 9), (4, 4, 7), (8, 8, 4)]),
    ],
}

STYLES = {
    'neosoul': dict(swing=0.56, unit=0.25, laid=(20, 10), feel={L_R: 0, L_L: 6, L_C: 4, L_M: 10},
                    top=(65, 79), line=(64, 86), roll=16, blue=0.12, antic=0.35,
                    tex={'pad': 5, 'comp': 6, 'sparse': 4, 'broken': 2, 'riff': 1, 'linechords': 5, 'block': 1, 'octaves': 3},
                    pace={'slow': 3, 'normal': 5, 'fast': 1}, lh='soft'),
    'souljazz': dict(swing=0.64, unit=0.5, laid=(6, 4), feel={L_R: 0, L_L: 2, L_C: 2, L_M: 3},
                     top=(65, 80), line=(62, 88), roll=8, blue=0.5, antic=0.3,
                     tex={'pad': 2, 'comp': 6, 'sparse': 3, 'broken': 1, 'riff': 4, 'linechords': 7, 'block': 3, 'octaves': 3},
                     pace={'slow': 2, 'normal': 5, 'fast': 2}, lh='shell'),
}
TEX_ZONE = {'pad': 0, 'comp': 0, 'sparse': 0, 'broken': 0, 'riff': 1, 'linechords': 2, 'block': 3, 'octaves': 3}


class Fresh:
    """Freshness memory: an item used recently is less likely, recovering over `horizon` bars."""
    def __init__(self): self.uses = {}
    def use(self, key, bar): self.uses.setdefault(key, []).append(bar)
    def f(self, key, bar, horizon):
        f = 1.0
        for b in self.uses.get(key, ()):
            d = bar - b
            if 0 <= d < horizon: f *= 0.12 + 0.88 * d / horizon
        return f


class Player:
    def __init__(self, key=0, style='neosoul', bpm=84, seed=1):
        self.key, self.style, self.bpm = key, style, bpm
        self.S = STYLES[style]
        self.rng = random.Random(seed)
        self.fresh = Fresh()
        self.notes = []            # (ms, length ms, pitch, velocity, layer)
        self.log = []
        self.step_ms = 60000.0 / bpm / 4
        self.voice = []            # last right-hand voicing
        self.tops = []             # recent top notes (for freshness)
        self.motifs = []           # remembered motifs
        self.last_tex = None; self.last_reg = 0
        self.dk = 0.0; self.ds = 0.0      # drift around the knob and slider
        self.knob = 0.3; self.slider = 0.3
        self.slider_fn = None             # slider position per bar (a take can move it smoothly)
        self.shape = 'steady'; self.swell = 1.0; self.push = 0.0
        self.sec_bar = 0; self.sec_bars = 1
        self.stop_at = None
        self.shift = 0                    # key change away from the home key (wild only)
        self.chords = []                  # chord log for the checks: (step, length, root, quality)

    # ------------------------------------------------------------------ time and touch
    def swung(self, beat):
        u = self.S['unit']; sw = self.S['swing']
        whole = math.floor(beat / (2 * u)) * 2 * u
        f = (beat - whole) / (2 * u)
        f2 = f / 0.5 * sw if f <= 0.5 else sw + (f - 0.5) / 0.5 * (1 - sw)
        return whole + f2 * 2 * u

    def ms(self, step, layer, s):
        t = self.swung(step / 4.0) * 4 * self.step_ms
        laid = self.S['laid'][0] + self.S['laid'][1] * (1 - s)
        t += laid * (1.0 if layer != L_L else 0.6) + self.S['feel'][layer] + self.push
        t += self.rng.uniform(-1, 1) * (2 + 5 * s)
        return t

    def vel(self, kind, s, pos, layer=L_R, top=False):
        base = 46 + 38 * s
        con = 4 + 30 * s
        v = base + {'X': 0.7 * con, 'x': 0, 'g': -1.1 * con}.get(kind, 0)
        v += math.sin(math.pi * clamp(pos, 0, 1)) * (2 + 14 * s) * self.swell
        if layer == L_L: v -= 10
        if layer == L_M: v += 6
        if top: v += 4 + 4 * s
        v += self.rng.uniform(-1, 1) * (2 + 3 * s)
        return int(clamp(v, 14 if kind == 'g' else 24, 118))

    def add(self, step, dur_steps, pitch, v, layer, s, extra_ms=0.0):
        while pitch > 93 and layer in (L_M, L_C): pitch -= 12
        if pitch < 28 or pitch > 100: return
        t = self.ms(step, layer, s) + extra_ms
        length = max(45.0, dur_steps * self.step_ms)
        if self.stop_at is not None:
            stop_ms = self.stop_at * 16 * self.step_ms
            if t >= stop_ms: return
            if t + length > stop_ms + 1500: length = stop_ms + 1500 - t
        self.notes.append((t, length, pitch, v, layer))

    def chord_notes(self, step, dur, ps, kind, s, pos, layer=L_R, roll=None):
        if not ps: return
        ps = sorted(ps)
        r = self.S['roll'] * (1.25 - s) if roll is None else roll
        for i, p in enumerate(ps):
            top = (i == len(ps) - 1 and layer == L_R)
            self.add(step, dur, p, self.vel(kind, s, pos, layer, top) - (0 if top else 3), layer, s, i * r)

    # ------------------------------------------------------------------ the controls, with drift
    def zone(self, k): return min(4, int(clamp(k, 0, 0.999) * 5))
    def keff(self): return clamp(self.knob + self.dk, 0, 1)
    def seff(self, frac):
        sh = {'build': -0.15 + 0.35 * frac, 'calm': 0.12 - 0.3 * frac, 'wave': 0.15 * math.sin(2 * math.pi * frac),
              'steady': 0.0, 'break': 0.05}[self.shape]
        sl = self.slider_fn(self.sec_bar + frac * self.sec_bars) if self.slider_fn else self.slider
        return clamp(sl + self.ds + sh, 0, 1)

    # ------------------------------------------------------------------ harmony
    def home_chord(self, degree):
        return ((self.key + MAJOR[degree % 7]) % 12, DIA_QUAL[degree % 7])

    def pick_path(self, home_q, z, bar):
        fam = home_q if home_q in ('maj', 'min', 'dom', 'hdim') else 'maj'
        items = []
        for p in P:
            if p['fam'] != fam or p['lvl'] > z: continue
            w = p['w'][self.style] * (2.5 if p['lvl'] == z else 1.3 if p['lvl'] == z - 1 else 0.6)
            if p['name'] == 'stay': w *= 2.0 if z == 0 else 0.3
            w *= self.fresh.f(('path', p['name'], fam), bar, 40)
            items.append((p, w))
        return wpick(self.rng, items)

    def build_chords(self, start, bars, home, z, pace, shift, move):
        """Chord segments (start step, length in steps, root pc, quality, bass pc) for a section."""
        hr, hq = home
        hr = (hr + shift) % 12
        segs = []
        st = start
        end = start + bars * 16
        mult = {'slow': 2.0, 'normal': 1.0, 'fast': 0.5}[pace]
        def put(r, q, beats, bass=None):
            nonlocal st
            n = int(beats * 4)
            if st >= end or n <= 0: return
            n = min(n, end - st)
            segs.append((st, n, r % 12, q, None if bass is None else bass % 12))
            st += n
        # moves from pads 9-12 start the section
        if move == 'surprise':
            opts = [(8, 'maj'), (3, 'maj'), (5, 'min'), (10, 'dom')] + ([(1, 'maj'), (9, 'dom'), (4, 'maj')] if z >= 2 else [])
            r, q = opts[self.rng.randrange(len(opts))]
            put(hr + r, q, 4)
        elif move == 'turn':
            put(hr, hq, 2); put(hr + 9, 'dom', 2); put(hr + 2, 'min', 2); put(hr + 7, 'dom' if z < 3 else 'alt', 2)
        elif move == 'walk':
            put(hr + 9, 'dom', 1); put(hr + 10, 'dom', 1); put(hr + 11, 'dom', 2)
        fam = hq if hq in ('maj', 'min', 'dom', 'hdim') else 'maj'
        A = self.pick_path(hq, z, self.bar_of(st))
        self.fresh.use(('path', A['name'], fam), self.bar_of(st))
        form = [A]
        if z >= 1 and bars >= 8 and A['name'] != 'stay' and self.rng.random() < 0.15 + 0.17 * z:
            B = self.pick_path(hq, z, self.bar_of(st))
            self.fresh.use(('path', B['name'], fam), self.bar_of(st))
            form = self.rng.choice([[A, A, B, A], [A, B], [A, A, B, B], [A, B, A, B]])
        self.log.append('    paths %s' % ' / '.join(p['name'] for p in form))
        k = 0
        while st < end:
            p = form[k % len(form)]; k += 1
            for c in p['ch']:
                beats = c[2] * mult
                if pace == 'fast': beats = max(2, beats) if p['bars'] <= 4 else c[2]
                q = hq if c[1] == H else c[1]
                bass = (hr + c[3]) if len(c) > 3 else None
                put(hr + c[0], q, beats, bass)
        # lead back home at the end of the section
        if z >= 1 and segs and self.rng.random() < 0.6:
            s0, n, r, q, b = segs[-1]
            if n >= 8 and (r, q) != (hr, hq):
                segs[-1] = (s0, n - 4, r, q, b)
                segs.append((s0 + n - 4, 4, (hr + 7) % 12, 'dom' if z < 3 else ('alt' if self.rng.random() < 0.5 else 'sus'), None))
        return segs

    def chord_at(self, segs, step):
        for s0, n, r, q, b in segs:
            if s0 <= step < s0 + n: return (r, q, b)
        s0, n, r, q, b = segs[-1]
        return (r, q, b)

    def colour(self, q, z, bar):
        lv = clamp(z + (1 if self.rng.random() < 0.2 else 0) - (1 if self.rng.random() < 0.2 else 0), 0, 4)
        opts = COLOURS[q][min(lv, len(COLOURS[q]) - 1)]
        return opts[self.rng.randrange(len(opts))]

    # ------------------------------------------------------------------ voicings
    def voicings(self, root, pcs, lo_top, hi_top, z):
        pcs = sorted(set((root + p) % 12 for p in pcs))
        out = []
        n = len(pcs)
        for r in range(n):
            order = pcs[r:] + pcs[:r]
            for b in range(40, 84):
                if b % 12 != order[0]: continue
                v = [b]
                for pc in order[1:]:
                    p = v[-1] + 1
                    while p % 12 != pc: p += 1
                    v.append(p)
                cands = [v]
                if len(v) >= 4 and z >= 1:
                    cands.append(sorted([v[-2] - 12] + v[:-2] + [v[-1]]))               # drop 2
                if len(v) >= 4 and z >= 2:
                    cands.append(sorted([v[-2] - 12, v[-4] - 12] + v[:-4] + [v[-3], v[-1]]))  # drop 2 and 4
                for c in cands:
                    if c[0] < 50 or c[-1] - c[0] > 19: continue
                    if lo_top <= c[-1] <= hi_top: out.append(c)
        return out

    def voice_chord(self, root, pcs, want_top, lo, hi, z):
        cands = self.voicings(root, pcs, lo, hi, z)
        if not cands: cands = self.voicings(root, pcs, lo - 6, hi + 6, z)
        if not cands: return []
        scored = []
        for c in cands:
            cost = abs(c[-1] - want_top) * 2.5
            if self.voice:
                cost += 0.3 * sum(min(abs(p - q) for q in self.voice) for p in c[:-1])
                if c == self.voice: cost += 3
            cost += 3.0 * self.tops[-8:].count(c[-1]) + 0.8 * self.tops[-24:].count(c[-1])
            scored.append((cost + self.rng.random() * 2.5, c))
        scored.sort()
        pick = scored[min(len(scored) - 1, int(self.rng.random() ** 2 * 3))][1]
        self.voice = pick
        self.tops.append(pick[-1])
        return pick

    def plan_tops(self, nchords, lo, hi, z):
        """A shape for the top notes of the chords in a phrase."""
        shape = self.rng.choice(['arch', 'fall', 'rise', 'valley', 'wave', 'arch', 'fall'])
        mid = self.rng.uniform(lo + 3, hi - 3)
        span = 3 + z + self.rng.randrange(4)
        out = []
        for i in range(nchords):
            x = i / max(1, nchords - 1)
            y = {'arch': math.sin(math.pi * x), 'fall': 1 - x, 'rise': x, 'valley': 1 - math.sin(math.pi * x),
                 'wave': 0.5 + 0.5 * math.sin(2 * math.pi * x)}[shape]
            out.append(mid - span / 2 + span * y)
        return out

    def lh(self, step, dur, root, q, bass, s, pos, kind='root'):
        b = root if bass is None else bass
        lowest = 36
        p = lowest + ((b - lowest) % 12)
        if p > 47: p -= 12
        notes = [p]
        if kind == 'shell':
            third = {'maj': 4, 'min': 3, 'dom': 4, 'sus': 5, 'hdim': 3, 'dim': 3, 'alt': 4}[q]
            sev = {'maj': 11, 'min': 10, 'dom': 10, 'sus': 10, 'hdim': 10, 'dim': 9, 'alt': 10}[q]
            r2 = p + 12 if p < 43 else p
            notes = [r2, r2 + sev] if self.rng.random() < 0.6 else [r2, r2 + third + 12]
            if self.rng.random() < 0.3: notes = [r2 + third, r2 + sev]          # rootless guide tones
        elif kind == 'fifth':
            notes = [p, p + FIFTH[q]]
        elif kind == 'tenth':
            notes = [p, p + 12 + TENTH[q]]
        elif kind == 'octave':
            notes = [p, p + 12]
        self.chord_notes(step, dur, notes, 'x', s, pos, L_L, roll=10 + 10 * (1 - s))

    # ------------------------------------------------------------------ lines
    def pool(self, root, q, z, home_root):
        sc = SCALES[q][1 if z >= 4 and q in ('maj', 'min', 'dom') and self.rng.random() < 0.5 else 0]
        pcs = set((root + x) % 12 for x in sc)
        if self.style == 'souljazz' and q in ('dom', 'maj', 'min') and z <= 3:
            pcs |= set((home_root + x) % 12 for x in BLUES)
        if self.style == 'neosoul' and q in ('maj', 'dom'):
            pcs |= set((root + x) % 12 for x in MAJ_PENTA)
        return sorted(pcs)

    def targets(self, root, q, z):
        t = TARGETS[q][:3 + min(z, 3)]
        return [(root + x) % 12 for x in t]

    def scale_step(self, p, steps, pool):
        if steps == 0: return p
        d = 1 if steps > 0 else -1
        for _ in range(abs(steps)):
            p += d
            while p % 12 not in pool: p += d
        return p

    def nearest_pc(self, p, pcs, rng_pick=2):
        cands = []
        for pc in pcs:
            q = p + ((pc - p) % 12)
            for c in (q - 12, q):
                cands.append((abs(c - p), c))
        cands.sort()
        k = min(len(cands) - 1, self.rng.randrange(rng_pick)) if rng_pick > 1 else 0
        return cands[k][1]

    def moves_for(self, contour, n):
        r = self.rng
        st = lambda: r.choice([1, 1, 1, 2])
        if contour == 'arch':
            up = max(1, n // 2); return [st() for _ in range(up)] + [-st() for _ in range(n - 1 - up)]
        if contour == 'fall': return [-st() for _ in range(n - 1)]
        if contour == 'rise': return [st() for _ in range(n - 1)]
        if contour == 'valley':
            dn = max(1, n // 2); return [-st() for _ in range(dn)] + [st() for _ in range(n - 1 - dn)]
        if contour == 'wave': return [(1 if i % 2 == 0 else -1) * st() for i in range(n - 1)]
        if contour == 'hook': return [0] * min(3, n - 1) + [-st() for _ in range(max(0, n - 4))]
        if contour == 'leap fall': return [r.choice([3, 4])] + [-st() for _ in range(n - 2)]
        return [(2 if i % 2 == 0 else -1) for i in range(n - 1)]             # zigzag

    def new_motif(self, s, bar):
        dens = 0.08 + 0.85 * s
        items = []
        for name, d, notes in LINE_RHY:
            w = math.exp(-((d - dens) ** 2) / 0.05) * self.fresh.f(('rhy', name), bar, 24)
            items.append(((name, notes), w))
        name, notes = wpick(self.rng, items)
        self.fresh.use(('rhy', name), bar)
        contour = wpick(self.rng, [(c, self.fresh.f(('contour', c), bar, 16)) for c in CONTOURS])
        self.fresh.use(('contour', contour), bar)
        m = dict(rhy=list(notes), moves=self.moves_for(contour, len(notes)), role=self.rng.randrange(3),
                 lift=self.rng.uniform(-4, 6), name=name + '/' + contour)
        return m

    def develop(self, m, how):
        m = dict(m); r = self.rng
        if how == 'sequence': m['lift'] += r.choice([-3, -2, 2, 3, 4])
        elif how == 'vary end':
            mv = list(m['moves'])
            for i in range(max(0, len(mv) - 2), len(mv)): mv[i] = r.choice([-2, -1, 1, 2, 3])
            m['moves'] = mv
        elif how == 'answer':
            mv = list(m['moves']); h = len(mv) // 2
            m['moves'] = mv[:h] + [-x for x in mv[h:]]
            m['role'] = (m['role'] + 1) % 3; m['lift'] -= 2
        elif how == 'invert': m['moves'] = [-x for x in m['moves']]
        elif how == 'fragment':
            h = max(2, len(m['rhy']) // 2)
            first = [(a, d) for a, d in m['rhy'][:h]]
            span = first[-1][0] + first[-1][1]
            if span <= 8: m['rhy'] = first + [(a + 8, d) for a, d in first]; m['moves'] = m['moves'][:h - 1] + [r.choice([-2, 2])] + m['moves'][:h - 1]
        elif how == 'displace':
            m['rhy'] = [(a + 2, d) for a, d in m['rhy'] if a + 2 < 16 or len(m['rhy']) > 6]
        return m

    def realize(self, m, start, segs, z, lo, hi, home_root, centre):
        """Turn a motif into pitches over the chords that sound at the time."""
        out = []
        prev = None
        rhy = m['rhy']; moves = m['moves']
        for i, (a, d) in enumerate(rhy):
            st = start + a
            r, q, _ = self.chord_at(segs, st)
            pool = self.pool(r, q, z, home_root)
            tg = self.targets(r, q, z)
            strong = (a % 8 == 0) or d >= 4 or i == len(rhy) - 1
            if prev is None:
                pc = tg[m['role'] % len(tg)]
                p = self.nearest_pc(int(centre + m['lift']), [pc], 1)
            else:
                mv = moves[i - 1] if i - 1 < len(moves) else 0
                p = self.scale_step(prev, mv, pool)
                if strong: p = self.nearest_pc(p, tg, 2)
            while p > hi: p -= 12 if p - 12 >= lo else 1
            while p < lo: p += 12 if p + 12 <= hi else 1
            if prev is not None and p == prev and moves and (i - 1 < len(moves)) and moves[i - 1] != 0:
                p = self.scale_step(p, 1 if self.rng.random() < 0.5 else -1, pool)
            out.append([st, d, p])
            prev = p
        # chromatic approach notes into strong notes (head: from knob step 2)
        for i in range(len(out) - 1):
            st, d, p = out[i]
            nst, nd, np_ = out[i + 1]
            if d <= 2 and (nd >= 4 or (nst - start) % 8 == 0) and self.rng.random() < 0.12 * z:
                out[i][2] = np_ - 1 if self.rng.random() < 0.6 else np_ + (2 if self.rng.random() < 0.5 else 1)
        # outside: shift the first half a half step up, then come back in (wild only)
        if z >= 4 and self.rng.random() < 0.3 and len(out) >= 4:
            for i in range(len(out) // 2): out[i][2] += 1
        return out

    def play_line(self, line, s, pos0, layer=L_M, octave=False, block=None, segs=None, z=0, frac_fn=None):
        for st, d, p in line:
            frac = frac_fn(st) if frac_fn else pos0
            ss = self.seff(frac)
            kind = 'X' if d >= 4 and self.rng.random() < 0.5 else 'x'
            if d <= 1 and self.rng.random() < 0.3 * ss: kind = 'g'
            length = d * (0.95 - 0.35 * ss * (1 if d <= 2 else 0.4))
            v = self.vel(kind, ss, frac, layer)
            # ornaments: a crushed blue note or a grace from below on long notes
            if d >= 4 and self.rng.random() < (0.12 + 0.3 * ss) * (self.S['blue'] if self.style == 'souljazz' else 0.4):
                gp = p - 1
                self.add(st, 0.4, gp, max(20, v - 18), layer, ss, -35)
            if block is not None and segs is not None:
                r, q, _ = self.chord_at(segs, st)
                chord_pcs = set((r + x) % 12 for x in TARGETS[q][:4])
                under = []
                c = p - 1
                while len(under) < 2 and c > p - 12:
                    if c % 12 in chord_pcs: under.append(c)
                    c -= 1
                if p % 12 not in chord_pcs and z >= 2: under = [p - 3, p - 6]          # passing diminished
                ps = [p - 12] + under + [p]
                self.chord_notes(st, length, ps, kind, ss, frac, L_R, roll=3)
            else:
                self.add(st, length, p, v, layer, ss)
                if octave: self.add(st, length, p - 12, max(20, v - 8), layer, ss, 4)

    def lick(self, start, segs, z, lo, hi, s, frac, bar):
        lst = [l for l in LICKS[self.style]]
        r, q, _ = self.chord_at(segs, start)
        items = [(l, self.fresh.f(('lick', l[0]), bar, 48)) for l in lst if q in l[1].split()]
        if not items: return False
        name, _, notes = wpick(self.rng, items)
        self.fresh.use(('lick', name), bar)
        base = r + 12 * ((lo + hi) // 24)
        while base + max(n[2] for n in notes) > hi: base -= 12
        while base + min(n[2] for n in notes) < lo - 3: base += 12
        cut = 1 if self.rng.random() < 0.25 and len(notes) > 4 else 0
        for n in notes[cut:]:
            a, d, off = n[0], n[1], n[2]
            p = base + off
            ss = self.seff(frac)
            if len(n) > 3: self.add(start + a, 0.4, p, max(20, self.vel('x', ss, frac, L_M) - 18), L_M, ss, -30)
            else: self.add(start + a, d * 0.92, p, self.vel('X' if d >= 4 else 'x', ss, frac, L_M), L_M, ss)
        self.log.append('      lick %s' % name)
        return True

    def run_into(self, end_step, target_p, n, segs, z, home_root, s, frac, up=None):
        r, q, _ = self.chord_at(segs, max(0, end_step - 1))
        pool = self.pool(r, q, z, home_root)
        if up is None: up = self.rng.random() < 0.5
        p = target_p
        ps = []
        for i in range(n):
            p = self.scale_step(p, -1 if up else 1, pool)
            ps.append(p)
        ps.reverse()
        if z >= 2 and self.rng.random() < 0.5: ps[-1] = target_p - 1 if up else target_p + 1
        for i, p in enumerate(ps):
            self.add(end_step - n + i, 0.9, p, self.vel('x', s, frac, L_M), L_M, s)

    # ------------------------------------------------------------------ the arc: one section
    def section(self, bar, bars, home, move):
        S = self.S
        k = self.keff(); z = self.zone(k)
        self.dk = clamp(self.dk + self.rng.uniform(-0.07, 0.07), -0.12, 0.12)
        self.ds = clamp(self.ds + self.rng.uniform(-0.08, 0.08), -0.14, 0.14)
        # texture
        items = []
        for t, w in S['tex'].items():
            if TEX_ZONE[t] > z: continue
            w *= self.fresh.f(('tex', t), bar, 28)
            if t == self.last_tex: w *= 0.1
            if t in ('linechords', 'octaves', 'block') and z >= 3: w *= 1.8
            sl = self.slider
            if t in ('pad', 'sparse'): w *= 1.6 - 1.0 * sl
            if t in ('comp', 'riff', 'broken'): w *= 0.6 + 0.9 * sl
            items.append((t, w))
        tex = wpick(self.rng, items)
        self.fresh.use(('tex', tex), bar); self.last_tex = tex
        # high or low
        reg = wpick(self.rng, [(r, (0.3 if r == self.last_reg else 1.0)) for r in (-5, -2, 0, 3, 5)])
        self.last_reg = reg
        pace = wpick(self.rng, [(p, w * (1 + (0.5 * z if p == 'fast' else 0)) * (1.6 if p == 'slow' and z == 0 else 1))
                                for p, w in S['pace'].items()])
        self.sec_bar, self.sec_bars = bar, bars
        self.shape = wpick(self.rng, [('build', 3), ('calm', 2), ('wave', 2), ('steady', 2), ('break', 1 + z * 0.4)])
        self.swell = self.rng.uniform(0.6, 1.2)
        self.push = self.rng.uniform(-6, 10) * self.slider
        if self.shift and self.rng.random() < 0.6: self.shift = 0
        elif z >= 4 and not self.shift and self.rng.random() < 0.25: self.shift = self.rng.choice([1, 2, -2, 3, 5, -3])
        elif z < 4: self.shift = 0
        shift = self.shift
        segs = self.build_chords(bar * 16, bars, home, z, pace, shift, move)
        hr = (home[0] + shift) % 12
        self.chords += [(sg[0], sg[1], sg[2], sg[3]) for sg in segs]
        self.log.append('bar %3d  %2d bars  %-10s reg %+d  %-6s %-6s knob %.2f z%d slider %.2f%s%s' % (
            bar, bars, tex, reg, pace, self.shape, k, z, self.slider + self.ds, '  key %+d' % shift if shift else '',
            '  [%s]' % move if move else ''))
        lo_t, hi_t = S['top'][0] + reg, S['top'][1] + reg
        lo_l, hi_l = S['line'][0] + reg, S['line'][1] + reg + (3 if z >= 3 else 0)
        frac = lambda st: (st - bar * 16) / float(bars * 16)
        getattr(self, 'tex_' + tex)(bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac)
        if move == 'fill':
            st = bar * 16
            r, q, _ = self.chord_at(segs, st + 8)
            tp = self.nearest_pc((lo_l + hi_l) // 2 + 4, self.targets(r, q, max(z, 2)), 1)
            self.run_into(st + 8, tp, 6, segs, max(z, 2), hr, self.seff(0.1), 0.1, up=True)
        # stop-time break: one hit, then space (bar 7 of 8)
        if self.shape == 'break' and bars >= 8:
            b0 = (bar + bars - 2) * 16
            keep = [n for n in self.notes if not (self.ms(b0 + 1, L_R, 0.5) - 30 <= n[0] < self.ms(b0 + 15, L_R, 0.5))]
            self.notes = keep

    # ------------------------------------------------------------------ textures
    def comp_hits(self, bar, bars, segs, z, lo_t, hi_t, frac, cell=None, lh_kind=None, top_moves=True, phrase=4):
        S = self.S
        s_mid = self.seff(0.5)
        if cell is None:
            dens = 0.05 + 0.9 * s_mid
            items = [((n, c), math.exp(-((d - dens) ** 2) / 0.04) * self.fresh.f(('cell', n), bar, 16)) for n, d, c in CELLS[self.style]]
            name, cell = wpick(self.rng, items)
            self.fresh.use(('cell', name), bar)
            self.log.append('    cell %s' % name)
        chord_starts = [sg[0] for sg in segs]
        tops = self.plan_tops(len(segs), lo_t, hi_t, z)
        cur_seg = -1; cur = None; cur_cols = None
        for b in range(bars):
            bc = list(cell)
            if b % phrase and self.rng.random() < 0.45:          # keep the cell, vary it a little
                hits = [i for i, c in enumerate(bc) if c in 'Xxg']
                if hits:
                    i = hits[self.rng.randrange(len(hits))]
                    if self.rng.random() < 0.5 and len(hits) > 1: bc[i] = '.'
                    elif i + 2 < 16 and bc[i + 2] in '.-': bc[i + 2] = bc[i]; bc[i] = '.' if self.rng.random() < 0.5 else bc[i]
            if self.rng.random() < 0.25 * self.seff(b / bars): bc[self.rng.choice([6, 10, 14])] = 'g'
            st0 = (bar + b) * 16
            # anticipation: the next chord on the and of 4
            nxt = st0 + 16
            antic = nxt in chord_starts and nxt < (bar + bars) * 16 and self.rng.random() < S['antic'] + 0.2 * self.seff(b / bars)
            if antic:
                for i in range(14, 16): bc[i] = '.'
                bc[14] = 'X'
            for i, c in enumerate(bc):
                if c not in 'Xxg': continue
                st = st0 + i
                look = st + 2 if (antic and i == 14) else st
                si = max(j for j, x in enumerate(chord_starts) if x <= look) if look >= chord_starts[0] else 0
                # how long it rings
                d = 1
                while i + d < 16 and bc[i + d] == '-': d += 1
                ss = self.seff((st - bar * 16) / (bars * 16.0))
                if ss < 0.45:                                       # monotone: let it ring to the next hit
                    j = i + 1
                    while j < 16 and bc[j] not in 'Xxg': j += 1
                    d = max(d, (j - i) * 0.95)
                if antic and i == 14: d = max(d, 3)
                r, q, bass = segs[si][2], segs[si][3], segs[si][4]
                if si != cur_seg:
                    cur_seg = si
                    cur_cols = self.colour(q, z, bar + b)
                    want = tops[si]
                    cur = self.voice_chord(r, cur_cols, int(round(want)), lo_t, hi_t, z)
                    if lh_kind:
                        lst = st if (antic and i == 14) else segs[si][0]
                        self.lh(lst, max(4, segs[si][1] * 0.9 if ss < 0.5 else 4), r, q, bass, ss, frac(lst), lh_kind)
                elif top_moves and self.rng.random() < (0.3 if segs[si][1] <= 16 else 0.5):
                    want = (self.voice[-1] if self.voice else tops[si]) + self.rng.choice([-2, 2, 3, -3])
                    cur = self.voice_chord(r, cur_cols, want, lo_t, hi_t, z)
                kind = c
                if c == 'g' and ss < 0.3: kind = 'x'
                notes = cur if kind != 'g' else cur[-2:]
                self.chord_notes(st, d, notes, kind, ss, frac(st))

    def tex_comp(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        lhk = 'root' if self.S['lh'] == 'soft' else wpick(self.rng, [('shell', 3), ('root', 1), ('tenth', 1)])
        if self.rng.random() < 0.25 and z >= 3: lhk = None
        self.comp_hits(bar, bars, segs, z, lo_t, hi_t, frac, lh_kind=lhk)
        self.phrase_endings(bar, bars, segs, z, lo_l, hi_l, hr, frac, every=4)

    def tex_pad(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        tops = self.plan_tops(len(segs), lo_t, hi_t, z)
        lhk = wpick(self.rng, [('root', 3), ('fifth', 2), ('tenth', 1 if self.style == 'souljazz' else 0.3), ('octave', 0.5)])
        for i, (st, n, r, q, bass) in enumerate(segs):
            ss = self.seff(frac(st))
            cols = self.colour(q, z, self.bar_of(st))
            v = self.voice_chord(r, cols, int(round(tops[i])), lo_t, hi_t, z)
            roll = None
            if ss > 0.6 and self.rng.random() < 0.35: roll = 45 + 40 * self.rng.random()     # a splash
            # inner voice moves: a sus or a 9 that resolves
            if v and n >= 8 and self.rng.random() < 0.55:
                third = {'maj': 4, 'min': 3, 'dom': 4}.get(q)
                idx = [j for j, p in enumerate(v[:-1]) if third is not None and (p - r) % 12 == third]
                if idx:
                    j = idx[0]
                    others = [p for i2, p in enumerate(v) if i2 != j]
                    self.chord_notes(st, n, others, 'X', ss, frac(st), roll=roll)
                    self.add(st, n * 0.45, v[j] + (5 - third), self.vel('X', ss, frac(st)) - 3, L_R, ss)
                    self.add(st + n // 2 + self.rng.choice([0, 1, 2]), n * 0.5, v[j], self.vel('x', ss, frac(st)) - 6, L_R, ss)
                else:
                    self.chord_notes(st, n, v, 'X', ss, frac(st), roll=roll)
            elif v:
                self.chord_notes(st, n, v, 'X', ss, frac(st), roll=roll)
                if n >= 8 and self.rng.random() < 0.4:            # re-strike with a new top note
                    v2 = self.voice_chord(r, cols, v[-1] + self.rng.choice([-3, -2, 2, 3, 4]), lo_t, hi_t, z)
                    self.chord_notes(st + n // 2 + self.rng.choice([0, 2, -2]), n / 2, v2, 'x', ss, frac(st))
            self.lh(st, n * 0.98, r, q, bass, ss, frac(st), lhk)
        # a slow counter line on top from knob step 1 (guide tones)
        if z >= 1 and self.rng.random() < 0.5:
            line = []
            for st, n, r, q, bass in segs:
                tg = self.targets(r, q, 1)[:2]
                p = self.nearest_pc(hi_t + 4, tg, 2)
                line.append([st + 8 if n >= 12 else st + 4, min(8, n - 4) if n > 6 else 3, p])
            self.play_line(line, self.seff(0.5), 0.5, L_C)
        self.phrase_endings(bar, bars, segs, z, lo_l, hi_l, hr, frac, every=4)

    def tex_sparse(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        for b in range(0, bars, 2):
            st = (bar + b) * 16 + self.rng.choice([0, 0, 2, -2 if b else 0])
            st = max(bar * 16, st)
            r, q, bass = self.chord_at(segs, st + 2)
            ss = self.seff(frac(st))
            cols = self.colour(q, z, bar + b)
            v = self.voice_chord(r, cols, self.rng.randrange(lo_t + 2, hi_t), lo_t, hi_t, z)
            self.chord_notes(st, self.rng.choice([3, 6, 10]), v, 'X', ss, frac(st))
            self.lh(st, 12, r, q, bass, ss, frac(st), 'root')
            # the answer: a short fragment, a second chord, or nothing
            ans = wpick(self.rng, [('line', 2 + z), ('chord', 2), ('rest', 2)])
            if ans == 'line' and b + 1 <= bars:
                m = self.new_motif(clamp(ss * 0.6, 0, 0.5), bar + b)
                m['rhy'] = [(a, d) for a, d in m['rhy'] if a < 16][:4]
                m['moves'] = m['moves'][:3]
                if len(m['rhy']) >= 2:
                    line = self.realize(m, (bar + b) * 16 + 8, segs, z, lo_l, hi_l - 4, hr, (lo_l + hi_l) / 2)
                    self.play_line(line, ss, frac(st), L_M)
            elif ans == 'chord':
                st2 = (bar + b + 1) * 16 + self.rng.choice([2, 4, 6, 10])
                if st2 < (bar + bars) * 16:
                    r, q, _ = self.chord_at(segs, st2)
                    v = self.voice_chord(r, self.colour(q, z, bar + b), (self.voice[-1] if self.voice else lo_t + 6) + self.rng.choice([-3, 2, 4]), lo_t, hi_t, z)
                    self.chord_notes(st2, 2, v, 'x', ss, frac(st2))

    def tex_broken(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        tops = self.plan_tops(len(segs), lo_t, hi_t, z)
        for i, (st, n, r, q, bass) in enumerate(segs):
            ss = self.seff(frac(st))
            v = self.voice_chord(r, self.colour(q, z, self.bar_of(st)), int(round(tops[i])), lo_t, hi_t, z)
            if not v: continue
            b = (r if bass is None else bass)
            low = 36 + ((b - 36) % 12)
            ps = [low, low + (FIFTH[q] if bass is None else 7)] + v
            step = 2 if ss < 0.6 else 1
            pat = self.rng.choice(['up', 'updown', 'roll'])
            seq = ps if pat != 'updown' else ps + ps[-2:0:-1]
            k = 0
            for t in range(0, n, step):
                p = seq[k % len(seq)] if pat != 'roll' else seq[min(k, len(seq) - 1)]
                k += 1
                if pat == 'roll' and k > len(seq): break
                lay = L_L if p < 55 else L_R
                ring = (n - t) if pat == 'roll' else step * (2.5 if ss < 0.5 else 1.5)
                self.add(st + t, ring, p, self.vel('X' if p == v[-1] else 'x', ss, frac(st), lay, p == v[-1]), lay, ss)

    def tex_riff(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        """Sixths or thirds in parallel: soul and gospel."""
        gap = self.rng.choice([8, 9, 3, 4])
        unit = self.rng.choice([1, 2])
        m = self.new_motif(clamp(self.seff(0.5) * 0.6, 0, 0.5), bar)
        for b in range(0, bars, unit):
            st = (bar + b) * 16
            mm = m if b % (2 * unit) == 0 else self.develop(m, self.rng.choice(['answer', 'sequence', 'vary end']))
            line = self.realize(mm, st, segs, max(1, min(z, 2)), lo_t + 2, hi_t + 3, hr, (lo_t + hi_t) / 2 + 3)
            for lst, d, p in line:
                r, q, bass = self.chord_at(segs, lst)
                pool = self.pool(r, q, 1, hr)
                lowp = p - gap
                while lowp % 12 not in pool: lowp -= 1
                ss = self.seff(frac(lst))
                kind = 'X' if d >= 4 else 'x'
                self.chord_notes(lst, d * (0.9 - 0.3 * ss), [lowp, p], kind, ss, frac(lst), roll=4)
        for st, n, r, q, bass in segs:
            self.lh(st, n * 0.95, r, q, bass, self.seff(frac(st)), frac(st), 'root' if self.style == 'neosoul' else 'shell')

    def line_phrase(self, bar, bars, segs, z, lo_l, hi_l, hr, frac, mode='single'):
        """A melody over 2-4 bars: motif, then develop it (repeat, sequence, answer...), with memory."""
        unit = 1 if self.rng.random() < 0.65 else 2
        recall = self.motifs and self.rng.random() < 0.25
        if recall:
            m = self.motifs[self.rng.randrange(len(self.motifs))]
            m = self.develop(m, self.rng.choice(['sequence', 'vary end', 'displace']))
            self.log.append('      recall %s' % m['name'])
        else:
            m = self.new_motif(self.seff(0.5), bar)
            self.log.append('      motif %s' % m['name'])
        if len(m['rhy']) and m['rhy'][-1][0] >= 16: unit = 2
        centre = (lo_l + hi_l) / 2
        forms = [['A', 'dev', 'dev', 'end'], ['A', 'dev', 'B', 'end'], ['A', 'rest', 'dev', 'end'],
                 ['A', 'dev', 'rest', 'lick'], ['A', 'B', 'dev', 'end']]
        form = forms[self.rng.randrange(len(forms))]
        b = 0; idx = 0
        while b < bars:
            what = form[min(idx, len(form) - 1)]; idx += 1
            st = (bar + b) * 16
            ss = self.seff(frac(st))
            if what == 'rest': b += 1; continue
            if what == 'lick' and z >= 2:
                if self.lick(st + self.rng.choice([0, 2, 4]), segs, z, lo_l, hi_l, ss, frac(st), bar + b):
                    b += 1; continue
            if what in ('end', 'lick') and b == bars - 1 and z >= 2 and self.rng.random() < 0.5:
                # run into the next phrase
                r, q, _ = self.chord_at(segs, min(st + 16, (bar + bars) * 16 - 1))
                tp = self.nearest_pc(int(centre + self.rng.uniform(-2, 6)), self.targets(r, q, z), 1)
                mm = self.develop(m, 'fragment')
                mm['rhy'] = [(a, d) for a, d in mm['rhy'] if a < 8]
                mm['moves'] = mm['moves'][:max(0, len(mm['rhy']) - 1)]
                if mm['rhy']: self.play_line(self.realize(mm, st, segs, z, lo_l, hi_l, hr, centre), ss, frac(st), L_M, octave=(mode == 'octave'))
                self.run_into(st + 16, tp, self.rng.choice([4, 6, 8]), segs, z, hr, ss, frac(st))
                b += 1; continue
            if what == 'A': mm = m
            elif what == 'B': mm = self.develop(m, self.rng.choice(['answer', 'invert']))
            else: mm = self.develop(m, wpick(self.rng, [('repeat', 2), ('sequence', 3), ('vary end', 3), ('answer', 2), ('fragment', 1), ('displace', 1)]))
            line = self.realize(mm, st, segs, z, lo_l, hi_l, hr, centre)
            self.play_line(line, ss, frac(st), L_M, octave=(mode == 'octave'), block=(mode == 'block') or None, segs=segs, z=z,
                           frac_fn=frac)
            b += unit
        self.motifs.append(m)
        self.motifs = self.motifs[-10:]

    def tex_linechords(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        # left hand comps (shells) with a light cell; the right hand plays lines
        cell = {'neosoul': ['X---------------', 'X-----------..x-', 'X-------x-------'],
                'souljazz': ['X.....x.........', '..x.....x.......', '....X.......X...', 'X...x.......x...']}[self.style]
        c = self.rng.choice(cell)
        for st, n, r, q, bass in segs:
            ss = self.seff(frac(st))
            self.lh(st, min(n, 12) * (0.95 if ss < 0.5 else 0.6), r, q, bass, ss, frac(st), 'shell' if self.style == 'souljazz' else 'fifth')
        if self.style == 'souljazz':
            for b in range(bars):
                for i, ch in enumerate(c):
                    if ch in 'Xx' and i > 0:
                        st = (bar + b) * 16 + i
                        r, q, bass = self.chord_at(segs, st)
                        self.lh(st, 2, r, q, bass, self.seff(frac(st)) * 0.8, frac(st), 'shell')
        for p0 in range(0, bars, 4):
            self.line_phrase(bar + p0, min(4, bars - p0), segs, z, lo_l, hi_l, hr, frac)

    def tex_octaves(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        tops = self.plan_tops(len(segs), lo_t - 6, hi_t - 6, z)
        for i, (st, n, r, q, bass) in enumerate(segs):
            ss = self.seff(frac(st))
            self.lh(st, n * 0.9, r, q, bass, ss, frac(st), 'shell' if self.style == 'souljazz' else 'fifth')
            v = self.voice_chord(r, self.colour(q, max(1, z - 1), self.bar_of(st)), int(tops[i]), lo_t - 8, hi_t - 6, z)
            if v: self.chord_notes(st + (2 if self.rng.random() < 0.4 else 0), min(n, 8) * 0.8, v[-3:], 'x', ss * 0.7, frac(st))
        for p0 in range(0, bars, 4):
            self.line_phrase(bar + p0, min(4, bars - p0), segs, z, lo_l + 5, hi_l + 4, hr, frac, mode='octave')

    def tex_block(self, bar, bars, segs, z, lo_t, hi_t, lo_l, hi_l, hr, frac):
        for st, n, r, q, bass in segs:
            ss = self.seff(frac(st))
            self.lh(st, n * 0.9, r, q, bass, ss, frac(st), 'root')
        for p0 in range(0, bars, 4):
            self.line_phrase(bar + p0, min(4, bars - p0), segs, z, lo_l + 3, hi_l, hr, frac, mode='block')

    # ------------------------------------------------------------------ endings at phrase ends
    def phrase_endings(self, bar, bars, segs, z, lo_l, hi_l, hr, frac, every=4):
        for p0 in range(every, bars + 1, every):
            st = (bar + p0) * 16          # the downbeat after the phrase
            if p0 == bars and self.rng.random() < 0.4: continue
            items = [('breath', 2), ('none', 3)]
            if z >= 1: items += [('slide', 2)]
            if z >= 2: items += [('fill', 3), ('run', 2 + z * 0.5)]
            if z >= 2 and self.style == 'souljazz': items += [('tremolo', 1 + self.slider)]
            items = [(e, w * self.fresh.f(('end', e), bar + p0, 12)) for e, w in items]
            e = wpick(self.rng, items)
            self.fresh.use(('end', e), bar + p0)
            ss = self.seff(p0 / float(bars))
            nst = min(st, (bar + bars) * 16 - 1)
            r, q, _ = self.chord_at(segs, nst)
            if e == 'run':
                tp = self.nearest_pc(int((lo_l + hi_l) / 2 + self.rng.uniform(-3, 5)), self.targets(r, q, z), 1)
                self.run_into(st, tp, self.rng.choice([4, 6, 8]), segs, z, hr, ss, p0 / float(bars))
            elif e == 'fill':
                self.lick(st - 8, segs, z, lo_l, hi_l, ss, p0 / float(bars), bar + p0)
            elif e == 'slide' and self.voice:
                v = [p + (1 if self.rng.random() < 0.5 else -1) for p in self.voice]
                self.chord_notes(st - 1, 1, v, 'x', ss, p0 / float(bars), roll=3)
            elif e == 'tremolo' and self.voice:
                a, b2 = self.voice[-1], self.voice[-1] - 12 if self.rng.random() < 0.5 else self.voice[-2]
                for i in range(8):
                    self.add(st - 8 + i, 0.9, a if i % 2 == 0 else b2, self.vel('x', ss, 0.8, L_R), L_R, ss)
            elif e == 'breath':
                cut0 = self.ms(st - 4, L_R, 0.5)
                self.notes = [n for n in self.notes if not (cut0 <= n[0] < self.ms(st, L_R, 0.5) - 30 and n[4] in (L_R, L_M))]

    # ------------------------------------------------------------------ helpers
    def bar_of(self, step): return int(step // 16)

    # ------------------------------------------------------------------ run a scripted performance
    def perform(self, script, total_bars):
        """script: list of (bar, what, value). what: 'pad' (1-7, held from that bar), 'release'
        (all pads let go: stop), 'knob', 'slider' (jump to a value), 'knob~', 'slider~' (glide from
        the last value to the next one), 'move' (surprise, turn, walk, fill = pads 9-12)."""
        ev = sorted(script, key=lambda e: e[0])
        rel = [e[0] for e in ev if e[1] == 'release']
        if rel: self.stop_at = rel[0]; total_bars = min(total_bars, rel[0] + 1)
        def ctl(kind, b):
            pts = [(e[0], e[2]) for e in ev if e[1] == kind]
            gl = [e[0] for e in ev if e[1] == kind + '~']
            if not pts: return getattr(self, kind)
            prev = [p for p in pts if p[0] <= b]
            nxt = [p for p in pts if p[0] > b]
            if not prev: return pts[0][1]
            x0 = prev[-1]
            g = [x for x in gl if x0[0] <= x <= b]
            if g and nxt:
                g0 = g[-1]; n1 = nxt[0]
                return x0[1] + (n1[1] - x0[1]) * (b - g0) / float(max(1, n1[0] - g0))
            return x0[1]
        self.slider_fn = lambda b: ctl('slider', b)
        bar = 0
        while bar < total_bars:
            pads = [e for e in ev if e[1] == 'pad' and e[0] <= bar]
            if not pads: bar += 1; continue
            self.knob = ctl('knob', bar); self.slider = ctl('slider', bar)
            home = self.home_chord(pads[-1][2] - 1)
            moves = [e for e in ev if e[1] == 'move' and e[0] == bar]
            move = moves[0][2] if moves else None
            length = wpick(self.rng, [(4, 1), (8, 5), (12, 1), (16, 2)])
            # a new pad, a move or a stop starts a new section; so does a new knob step
            nxt = [e[0] for e in ev if e[0] > bar and e[1] in ('pad', 'move', 'release')]
            z0 = self.zone(self.knob)
            for b2 in range(bar + 1, bar + length):
                if self.zone(ctl('knob', b2)) != z0: nxt.append(b2); break
            if nxt: length = min(length, min(nxt) - bar)
            length = max(1, min(length, total_bars - bar))
            self.section(bar, length, home, move)
            bar += length
        return self.notes

    def write(self, name):
        ns = sorted(self.notes)
        last = {}
        out = []
        for t, l, p, v, L in ns:
            if p in last:
                j = last[p]
                t0, l0, p0, v0, L0 = out[j]
                if t0 + l0 > t - 8: out[j] = (t0, max(30, t - 8 - t0), p0, v0, L0)
            last[p] = len(out)
            out.append((t, l, p, v, L))
        ev = []
        for t, l, p, v, L in out:
            ev.append((int(t + 200), p, v, L)); ev.append((int(t + l + 200), p, 0, L))
        ev.sort(key=lambda e: (e[0], e[2] != 0))
        with open(name + '.csv', 'w') as f:
            for e in ev: f.write('%d,%d,%d,%d\n' % e)
        with open(name + '.chords', 'w') as f:
            for st, n, r, q in self.chords: f.write('%d,%d,%d,%s\n' % (st, n, r, q))
        with open(name + '.log', 'w') as f:
            f.write('\n'.join(self.log) + '\n')
        return len(out), ev[-1][0] / 1000.0
