# Jam mode: test lab

This is a test bench for the jam-mode engine. It runs on a computer, not on the controller.
Nothing in this folder is built into the firmware: the build workflow only watches `Noise/**`
and `version.txt`.

## Versions

Every change gets a new number, the same way as the firmware: a fix or tweak bumps the decimal
(3.0 → 3.1), a new feature bumps the whole number (→ 4.0). The mp3 examples carry the number in
their name, e.g. `jam-3.0-neosoul-take.mp3`.

| Version | What changed |
| --- | --- |
| Jam 1.0 | The first jam mode, in firmware Noise 20.0 test 1. Rejected: "a kid toying on a piano" |
| Jam 2.0 | This test lab: comps on the chord you press, knob = fullness, slider = energy. Too predictable, the same high note again and again |
| Jam 3.0 | Plays in phrases with ideas and endings, remembers and develops them, plans the top notes, wanders through chords around your home chord, mood drifts by itself |
| Jam 4.0 test 1 | New concept, first sketch: a phrase book of 13 hand-written neo-soul pieces strung together on one chord, calm → building → peak → settling every 8 bars (`jam4_test1.py`). Rejected: "always the same feel, the same notes, no real change" |
| Jam 5.0 test 1 | Strategy change: three hand-written one-minute pieces, one per direction, with big changes inside (sections, chords, key, high/low, loud/soft): A soul-jazz blues, B funk groove, C moving harmony (`sketches5.py`). The user picks the direction that sounds alive. Verdict: A and C "not good but OK enough", B not chosen |
| Jam 6.0 | Back to a generator, built on the Concept tab of the library doc: it draws on a compendium of keys knowledge (chord paths, colours, voicings, comping rhythms, line rhythms and shapes, licks, endings, textures) on three levels: sections (texture, high/low, chord pace, build/calm/break), phrases (chord path from home and back, motif stated, varied, answered, recalled) and hands (voicing, rhythm, touch, timing). A freshness memory keeps a long take from repeating. Knob = the head (linear → wild), slider = the hands (monotone → expressive). Neo-soul and soul-jazz styles (`jam6.py`, Python for now) |
| Jam 7.0 | Jam 6.0 moved to C++ and into the firmware (`Noise/jam.h`, released in Noise 21.0), with six styles: neo-soul, gospel, soul, blues, jazz, funk, each with its own chord paths, colours, comping rhythms, licks and feel. Pad 8 + knob = key, pad 8 + slider = style, taps on pad 8 = tap tempo. Checked with `perform7.cpp`: no 4 bars come back far apart in 10-minute takes, no hanging notes |

## Files

- `perform7.cpp` drives Jam 7.0 (`../Noise/jam.h`) the way the firmware does: a 72-bar tour per
  style through the corners of knob and slider, 10 minutes hands-off per style, and an edge test.
  Build: `g++ -O2 -Wall -Wextra -Wshadow -DJAM_LAB -I../Noise perform7.cpp -o perform7`. Each take
  writes a `.csv`, a `.log` and a `.chords` file; check them with `repeat6.py`, render with `render2.py`.
- `jam6.py` is Jam 6.0, the player (Python for now, so the music can be tuned quickly; the tables
  and logic are kept simple so they can move to C++ on the controller).
- `perform6.py` holds the Jam 6.0 takes: a tour through the four corners of knob and slider for
  neo-soul and for soul-jazz, and 10 minutes hands-off. Each take writes a `.csv` (notes), a
  `.log` (what the player chose per section) and a `.chords` file.
- `repeat6.py` checks a take: do any 4 bars come back far apart (should not), how much the top
  note of the chords moves, how busy and loud each 16 bars are, and which long notes rub against
  the chord.
- `sketches5.py` is the Jam 5.0 test: three pieces written by hand, note by note, with a small
  notation (bar, beat, length, notes, loudness, hand). It writes one CSV per piece.
- `jam4_test1.py` is the Jam 4.0 test: the phrase book idea in Python, one chord, 32 bars.
- `jam3.h` is Jam 3.0, the current engine (header-only, no heap, no STL).
- `perform3.cpp` holds the Jam 3.0 performances: long takes of 32–64 bars. Each one writes
  `jam-3.0-<name>.csv` and `jam-3.0-<name>.log` (the player's choice for every phrase).
- `variety.py` measures how much the top note of the chords moves, per 16 bars.
- `jam2.h` is engine v2: a keys player that comps on the chord you choose. It is header-only, with
  no heap and no STL, so it can move to the ESP32 later.
- `perform.cpp` holds the scripted "performances": press pads, turn the knob, move the slider. It
  writes CSV files with the columns ms, note, velocity, layer.
- `look.py` prints a performance bar by bar. The note prefixes are R (right-hand chords),
  L (left hand), C (counter-melody) and M (melody or fill).
- `clash.py` counts melody notes a half step above a sounding chord note. The target is 0.
- `render2.py` is a simple piano renderer (additive strings, small room, no drums) that writes mp3
  through ffmpeg.

## Run

Jam 7.0:

```
g++ -O2 -Wall -Wextra -Wshadow -DJAM_LAB -I../Noise perform7.cpp -o perform7 && ./perform7 out
```

Jam 6.0:

```
python3 perform6.py out
python3 repeat6.py out/jam-6.0-neosoul-tour.csv 82
python3 render2.py "out/jam-6.0-neosoul-tour.csv=out/jam-6.0-neosoul-tour.mp3"
```

Jam 5.0 test 1:

```
python3 sketches5.py
python3 render2.py "jam-5.0-test-1-A-soul-jazz-blues.csv=jam-5.0-test-1-A-soul-jazz-blues.mp3"
```

Jam 3.0:

```
g++ -O2 -Wall -std=c++17 perform3.cpp -o perform3 && ./perform3
python3 variety.py 'jam-3.0-*.csv'
python3 clash.py
python3 render2.py "jam-3.0-neosoul-take.csv=jam-3.0-neosoul-take.mp3"
```

Jam 2.0:

```
g++ -O2 -Wall -std=c++17 perform.cpp -o perform && ./perform
python3 look.py ns1_plain_soft.csv 80 8
python3 clash.py
python3 render2.py "ns1_plain_soft.csv=ns1.mp3"
```

## Status (2026-12-13): Jam 6.0

The user's direction after Jam 5.0: a generator that draws on all the keys knowledge, not a phrase
book or sample player ("I just need it to not be repetitive"; they record long takes and sample
from them). Decided: one MIDI channel, hold a chord pad to play (it starts there, then wanders and
comes back), let go of all pads to stop, no sustain pedal, clock else 90 BPM with tap tempo on
pad 8.

How Jam 6.0 plays:

- **Sections (4–16 bars), by themselves:** a texture (pad chords with inner movement, comping
  cells, sparse call and answer, broken chords, sixths/thirds riffs, lines over left-hand chords,
  octave melody, block chords), high or low on the keyboard, chord pace (slow, normal, fast), a
  shape (build, calm, wave, steady, or a stop-time break).
- **Chords:** a section takes one chord path from the home chord and back (sometimes two, as
  A A B A). The knob opens the paths step by step: stay and vamps → common progressions →
  secondary dominants, backdoor, borrowed, passing diminished, gospel 7-3-6 → tritone subs,
  chromatic and mediant moves → side-slips, cycles, pedal points, altered chains and short key
  changes.
- **Phrases:** motifs from line rhythms and shapes, then repeated, moved up or down, changed at the
  end, answered, cut into pieces or shifted in time; old motifs come back now and then. Licks from
  the library, runs into the next phrase, fills, slides, tremolos, breaths.
- **Hands (slider):** loudness and contrast, accents and ghost notes, swells, how busy the comping
  and lines are, long ringing notes or short ones, laid back or pushing, rolls and splashes.
- **Freshness memory:** textures, paths, comping cells, line rhythms, shapes, licks and endings
  used lately become less likely, and the top note avoids notes it just used.

Checks on the three takes (`repeat6.py`): no 4-bar stretch comes back anywhere far apart (most
alike pair 0.14–0.32 on a 0–1 scale), 25–28 different top notes with none above 12%, and only
1–3% of long notes rub against the chord, mostly in the wild parts.

## Status (2026-12-13): Jam 5.0 test 1

The user's verdict on Jam 4.0 test 1: "It's always the same feel. The same notes, no real change.
This is not working. You need to rethink the strategy." Also: "The piano doesn't matter. It's the
musicality that matters."

What went wrong in Jam 1–4: only small things changed (which notes, which rhythm), while the big
things that make music feel alive stayed fixed for the whole take: the same chord, the same
register, the same loudness, the same texture. Test 4.0 even stayed on one chord.

New strategy: first find out by ear what "alive" means, then build the player. Three one-minute
pieces, written by hand like a pianist would play them, each a different direction:

- **A, soul-jazz blues** (F, 100 BPM, swung): a gospel intro, a riff tune over a 12-bar blues
  (riff, riff again, answer), a solo chorus that starts low and simple and climbs to a climax
  (a hammered high note, a fast run, octaves), then the intro comes back and a blues ending.
- **B, funk groove** (E, 104 BPM): starts with the left-hand riff alone, chords join, short
  melody answers, everything stops for one hit and a pickup, comes back, moves up a key, a run
  down in both hands and one last hit.
- **C, moving harmony** (Db, 72 BPM, laid back): a 4-bar melody played four times, each time over
  new chords (plain, then twice as many, then surprising ones, then strong with the melody in
  octaves), then a quiet ending that slows down.

Waiting for the user's choice. The player gets built around the direction that sounds alive.

## Status (2026-12-13): Jam 4.0 test 1

The user's verdict on Jam 3.0: "It always sounds like it's hitting the same note over and over.
Boring and not very exciting or musical." Measured: about 80% of all notes were the same 5 notes,
7–9 of 10 chords repeated the one before, and most phrases stayed on the home chord.

The flaw behind Jam 1–3: formulas calculate every note (best shape, best top note, safest melody
note), and the safe answer is always the same few notes; clashes were blocked, so there was no
tension. New concept (Jam 4.0): a phrase book of short pieces written by hand, note by note
(moving inner voices, sidesteps, planing, blues fills, sixths, runs, a bright #11), strung
together with memory and a tension arc. Randomness picks pieces, never notes.

Test 1 lesson: hand-written pieces also repeat a note if they all start from the same chord shape.
The home chord now has five shapes with different top notes (3rd, 5th, 6th, 7th, 9th).

Verdict: rejected (see Jam 5.0 test 1 above).

## Status (2026-12-13): Jam 3.0

Decided with the user:

- **Chords:** the pad you press is home. The player moves to other chords by itself along known
  routes and every phrase starts at home again. How far it wanders follows the knob.
- **Mood:** fullness and energy drift slowly around the knob and slider (a gentle, fixed amount).
  Moving the knob or slider takes over at once.
- Pads 9–12 keep their jobs: surprise chord, turnaround (back home), walk-up, fill.

How Jam 3.0 plays:

- Phrases of 2, 4 or 8 bars, on the 2/4/8-bar grid. Each has an idea (pad, comp, stabs, strum,
  riff, block chords, lick + chord answer, rest), an ending (anticipation, slide, breath, fill,
  run, tremolo), a chord route and a shape for the top notes (arch, fall, rise, wave, valley,
  held).
- Memory of the last 8 phrases: new (40%), repeat with a twist (30%), answer (15%), recall an
  older one (15%). Never more than two phrases in a row on the same idea.
- Voicing: the top note is chosen first from the phrase's shape, then the chord is built under it.
- Knob zones: 0 plain, 1 rich, 2 moves and fills, 3 + counter-melody, 4 + lead.
- Not yet confirmed with the user: while a chord pad is held, the player stays on that chord.
- Jam 3.0 keeps playing after you let go of the pad (`stopOnRelease = false`). In the firmware the
  clock stop from Koala or Drambo would end it. Not decided with the user yet.

Measured (top notes per 16 bars): Jam 2.0 used 2–7 different top notes, Jam 3.0 uses 6–12 in the
takes, except the calm low-knob take (3).

Open: the user's verdict on the Jam 3.0 mp3s. Only neo-soul and funk are built.

## Status of Jam 2.0 (2026-12-13)

These are the design decisions so far. The full record is the "Design so far" section of the
library doc "Jam mode – the keys player's library".

| Control | Job |
| --- | --- |
| Pads 1–7 | The 7 chords of the key; a press changes the chord instantly |
| Pad 8 | Settings: hold it and turn the knob to choose the key, or move the slider to choose the style. A preview plays each time |
| Pads 9–12 | Moves: surprise chord, turnaround, walk-up, fill |
| Knob | Fullness: plain chords, then richer colours, then small moves and fills, then counter-melody, then lead |
| Slider | Energy: soft, even and laid back at the bottom; loud, accented, short and pushing at the top |

Two styles are built so far: neo-soul and funk.

### Known problem

The top note of the chords barely moves: example 1 only alternates C5 and Bb4. The voicing picker
minimises finger movement, pulls toward a fixed centre and penalises top-note jumps. The
counter-melody hovers on one or two notes for the same reason.

### New direction from the user (not built yet)

The goal is an improvising player, "an endless phrasing thing" that is human, evolving and
sometimes bluesy. It plays to the clock from Koala or Drambo and gets recorded as long takes;
the user then picks the best parts. Planned redesign:

- It thinks in phrases and ideas, not in steps.
- It remembers and develops what it played.
- Its mood drifts by itself over time.
- The knob and slider set the centre the player roams around.
- Human details throughout: rolled or strummed chords, push and pull against the beat, swells,
  blue notes.

These two questions were answered on 2026-12-13 (B for both; see the Jam 3.0 status above):

1. Who chooses the chords? (A) the pads, or (B) a pad sets home and the player wanders.
2. Should the mood drift by itself?
