# Jam mode v2: test lab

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

## Files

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
