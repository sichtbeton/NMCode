# NMSVE – Noise Machine (Straight Vibing Edition)

Firmware for the NMSVE BLE MIDI controller, with **wireless updates from iPad or iPhone**.

- Code: [`Noise/Noise.ino`](Noise/Noise.ino)
- Version number: [`version.txt`](version.txt)
- One-time USB flash with a Mac: [`docs/MAC-FLASHING.md`](docs/MAC-FLASHING.md)
- Old code: [`archive/`](archive/) (original NMCode, and a frozen copy of Noise 14.2 for USB restore)

Every change you save on GitHub is built in the cloud automatically (about 5 minutes).
The finished files appear under **Releases** (right side of the repository page).

## Version numbers

Every version is called **Noise** plus a number, for example **Noise 16.0 - Simple updates**.
The number and description are in [`version.txt`](version.txt):

```
16.0
Simple updates (no rollback) + version over Bluetooth
```

- **Bug fix or small tweak:** raise the number after the dot: 16.0 → 16.1 → 16.2 …
- **New feature or bigger change:** next whole number: 16.x → 17.0
- Line 2 says in plain words what changed.
- **Test version (a step sideways, not forward):** keep the number and add `test` and a count: `16.8 test 1`, `16.8 test 2` … It shows up on the Releases page marked as a pre-release.
- **Every change needs a new number.** If you forget, the build stops with a message telling you to change it.

| Version | What |
|---|---|
| Noise 14.2 | Original starting point. USB restore file on the Releases page (no wireless update) |
| Noise 15.0 | Wireless update + rollback (Noise 14.2 code unchanged) |
| Noise 16.0 | Simpler: every update is kept, no confirming. Version readable over Bluetooth |
| Noise 16.1 | Knob: faster, reaches both ends, steady when still, no more recalibrating |
| Noise 16.2 | Knob: follows instantly (also fast wiggles), more reactive, remembers its range after power-off |
| Noise 16.3 | Knob: less delay (sends more often, correct MIDI timing) |
| Noise 16.4 | Knob: asks the iPad for a faster Bluetooth connection |
| Noise 16.5 | Clean-up: fixes menu, clock blink and knob range glitches, removes old code |
| Noise 16.6 | Knob: no more trailing after fast turns (sends less often, always the newest value) |
| Noise 16.7 | Knob: original speed (full processor speed, fast reading, sends every 12 ms) |
| Noise 16.8 | Knob: sends only when Bluetooth is free, so values never pile up |
| Noise 16.8 test 1 | Test: original manufacturer knob code inside Noise 16.8 (jitter expected) |
| Noise 16.8 test 2 | Test: Noise 16.8 with simple Bluetooth like the original (no pairing) |
| Noise 16.9 | Solid base: pairing + auto reconnect, simple Bluetooth, knob reaches 0 and 127 sooner |
| Noise 16.10 | Knob: factory correction (felt worse, replaced by 16.11) |
| Noise 16.11 | Knob: back to 16.9, with 0 and 127 reached 10% before each end |
| Noise 17.0 | Clean slate: stable base. Less battery while waiting, quick reconnect after a dropout, tidy-up |
| Noise 18.0 | CC mode: pads CC 101–112 (momentary), slider CC 113, knob CC 100 (+ pad = CC 50–61). Replaces Z4CC |
| Noise 19.0 | Slider and knob swapped: slider = velocity + CC 100 (+ pad = pad CC), knob = octave (CC 113 in CC mode) |
| Noise 20.0 | Two chord modes: chord mode 1 (free neo-soul colors) and chord mode 2 (always fits a key). New power-on and menu pads |
| Noise 20.0 test 1 | Test: jam mode (an improviser on Pad 12). Switching on always starts in normal mode; Pad 9 = CC. See "Test: jam mode" below |

**Which version is on the controller?**
- In update mode, the page at `http://192.168.4.1` says "Running now: Noise …".
- Over Bluetooth (from 16.0): a free app like **nRF Connect** or **LightBlue** → NMSVE → Device Information → **Model Number**.

## Update from the iPad or iPhone

1. **Change the code:** open `Noise/Noise.ino` on github.com, tap the pencil, edit.
   Then open `version.txt` and give it a new number and description. Tap **Commit changes** each time.
2. **Wait about 5 minutes**, then open **Releases** and tap the newest version.
   Download **`noise-<number>-ota-update.bin`** (NOT the "factory-usb-only" file). It goes to Files → Downloads.
   If there is no new release, open the **Actions** tab: a red ✗ means the build failed, and tapping it shows why.
3. **Start update mode:** switch the controller off. Hold **Pad 1 + Pad 4** and switch it on.
   Keep holding for 2 seconds, until the blue and green LEDs flash 3 times. The blue LED then blinks slowly.
4. **Connect:** Settings → Wi-Fi → **NMSVE-Update**, password **`jensjens`**.
   "No Internet Connection" is normal.
5. **Upload:** in Safari, type **`http://192.168.4.1`**, choose the file, tap **Upload**.
   Green LED = done. The controller restarts with the new version. **That's it.**

## LEDs in update mode

| What you see | Meaning |
|---|---|
| Blue blinking slowly | Ready, waiting for upload |
| Blue blinking fast | Uploading |
| Green on | Upload worked, restarting |
| Blue and green flashing in turn | Upload failed, nothing changed. Reload the page and try again |

## Going back to an older version

Every version stays on the **Releases** page. Download the older version's `…-ota-update.bin`
and upload it the same way.

## Rules (so nothing breaks)

- **Never edit `Noise/ota_recovery.cpp`.** It runs update mode. The build refuses to run if it changes.
- If update mode itself ever stops working, only a computer can fix the controller.
- If a new version is broken but update mode still works: upload an older or fixed version.

## Controls

**Normal mode**
- **Pads:** notes. **Knob:** 4 zones = octaves 1–4 (green LED on in zones 1 and 3).
- **Slider:** CC 100 and velocity; while a pad is held, CC 50 + pad + zone × 12 for that pad.

**CC mode** (green LED steadily on)
- **Pads:** CC 101–112, momentary (127 on press, 0 on release).
- **Slider:** CC 100; while a pad is held, CC 50–61 for that pad.
- **Knob:** CC 113.

**Chord mode 1 – free colors** (green LED off)
- **Pads:** one chord each, root C to B (Pad 1 = C, Pad 12 = B), velocity 100.
- **Slider:** 8 colors – maj9 · 6/9 · maj7#11 · m9 · m11 · 13 · 7#9 · 9sus4.
- **Knob:** 4 voicings – close · inverted · open · open + bass note.

**Chord mode 2 – always fits a key** (green LED off)
- **Pads:** one chord each, root C to B; each pad gets the chord type that fits the chosen key.
- **Slider:** 5 richness levels, from plain triad to rich extended chords.
- **Knob:** the same 4 voicings.
- Slider and knob send no MIDI in the chord modes.

**All modes**
- MIDI channel 1–8 works in all modes. The knob and slider learn their range by themselves and remember it.
- **Hold on power-on:** Pad 1–8 = MIDI channel 1–8 · Pad 9 = normal mode (green blinks 1×) ·
  Pad 10 = chord mode 1 (2×) · Pad 11 = chord mode 2 with the last key (3×) · Pad 12 = CC mode (4×) ·
  Pad 9 + Pad 12 = knob calibration (15 s, optional) · **Pad 1 + Pad 4 (2 s) = update mode**
- **Hold 4 corners for 3 s:** menu (all notes off, then Pad 1–8 = channel, Pad 9 = normal, Pad 10 = chord mode 1,
  Pad 11 = chord mode 2, Pad 12 = CC mode).
- **Choosing the key (chord mode 2):** in the menu press Pad 11. Green blinks fast: within 3 s press the pad of the
  key you want (Pad 1 = C … Pad 12 = B). Do nothing and the key stays as it was. Pick Pad 11 again any time to change the key.
- All settings are stored and survive power-off and updates.

## Test: jam mode (Noise 20.0 test 1)

Only in the test version. Everything else plays exactly as in 20.0, except how modes are chosen:

- **Switching on with nothing held = normal mode, every time** (the mode is no longer remembered).
- **Hold on power-on:** Pad 9 = CC mode (green 1×) · Pad 10 = chord mode 1 (2×) · Pad 11 = chord mode 2 (3×) ·
  Pad 12 = **jam mode** (4×). Chord mode 2 and jam mode then blink fast for 3 s: tap the key's pad
  (Pad 1 = C … Pad 12 = B), or nothing to keep the last key. Channel, calibration and update mode as before.
- **Menu:** Pad 9 = CC · Pad 10 = chord 1 · Pad 11 = chord 2 · Pad 12 = jam. Choosing the mode you are already in = back to normal.

**Jam mode**
- **Hold pads:** it improvises from those notes, in your key, in time with the app (it follows the app's MIDI clock;
  without one it plays at 92 BPM). **Let go:** it stops. Change the pads and it follows, finding a musical way to the new chord.
- **Knob = adventure.** Left: calm, simple, even loudness, tidy timing, repeats its idea. Right: bold and jazzy —
  passing notes, blue notes, turnarounds (two-five, back door, passing chords), soul runs, big dynamics, loose swing.
- **Slider = speed**, from slow and sparse to fast and packed.
- Green LED blinks on the beat while it plays. Slider and knob send no MIDI.
- The engine is in [`Noise/jam.h`](Noise/jam.h).

## Technical facts

- ESP32 Arduino core 2.0.17, ESP32 Dev Module, CPU 80 MHz, flash DIO 80 MHz.
- Partition scheme: Minimal SPIFFS (two 1.9 MB app slots, needed for wireless updates).
- Update mode lives in `Noise/ota_recovery.cpp`, through the core hook `initVariant()` (runs before `setup()`).
- `Noise.ino` is the Noise 14.2 code; the only change is that the Bluetooth Device Information field
  (Model Number, 0x2A24) now reports the version name instead of "v14.2-REFINED".
- Originally based on [thisisnoiseinc/NMCode](https://github.com/thisisnoiseinc/NMCode) and neilbags' BLE MIDI example.
