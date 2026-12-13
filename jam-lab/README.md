# Jam mode v2: test lab

This is a test bench for the jam-mode engine. It runs on a computer, not on the controller.
Nothing in this folder is built into the firmware: the build workflow only watches `Noise/**`
and `version.txt`.

## Files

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

```
g++ -O2 -Wall -std=c++17 perform.cpp -o perform && ./perform
python3 look.py ns1_plain_soft.csv 80 8
python3 clash.py
python3 render2.py "ns1_plain_soft.csv=ns1.mp3"
```

## Status (2026-12-13)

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

Two questions are still open:

1. Who chooses the chords? (A) the pads, or (B) a pad sets home and the player wanders.
2. Should the mood drift by itself?
