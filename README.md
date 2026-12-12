# NMSVE – Noise Machine (Straight Vibing Edition)

Firmware for the NMSVE BLE MIDI controller, with **wireless updates from iPad or iPhone** and **automatic rollback**.

- Code: [`Noise/Noise.ino`](Noise/Noise.ino)
- Version number: [`version.txt`](version.txt)
- One-time USB flash with a Mac: [`docs/MAC-FLASHING.md`](docs/MAC-FLASHING.md)
- Old code: [`archive/`](archive/) (original NMCode, and a frozen copy of Noise 14.2 for USB restore)

Every change you save on GitHub is built in the cloud automatically (about 5 minutes).
The finished files appear under **Releases** (right side of the repository page).

## Version numbers

Every version is called **Noise** plus a number, for example **Noise 15.0 - OTA update + rollback**.
The number and description are in [`version.txt`](version.txt):

```
15.0
OTA update + rollback
```

- **Bug fix or small tweak:** raise the number after the dot: 15.0 → 15.1 → 15.2 …
- **New feature or bigger change:** next whole number: 15.x → 16.0
- Line 2 says in plain words what changed.
- **Every change needs a new number.** If you forget, the build stops with a message telling you to change it.

| Version | What |
|---|---|
| Noise 14.2 | Original starting point. USB restore file on the Releases page (no wireless update) |
| Noise 15.0 | Wireless update + rollback (Noise 14.2 code unchanged) |

## Update from the iPad or iPhone

1. **Change the code:** open `Noise/Noise.ino` on github.com, tap the pencil, edit.
   Then open `version.txt` and give it a new number and description. Tap **Commit changes** each time.
2. **Wait about 5 minutes**, then open **Releases** and tap the newest version.
   Download **`noise-<number>-ota-update.bin`** (NOT the "factory-usb-only" file). It goes to Files → Downloads.
   If there is no new release, open the **Actions** tab: a red ✗ means the build failed, and tapping it shows why.
3. **Start update mode:** switch the controller off. Hold **Pad 1 + Pad 4** and switch it on.
   Keep holding for 2 seconds, until all LEDs flash 3 times. The blue LED then blinks slowly.
4. **Connect:** Settings → Wi-Fi → **NMSVE-Update**, password **`jensjens`**.
   "No Internet Connection" is normal.
5. **Upload:** in Safari, type **`http://192.168.4.1`**, choose the file, tap **Upload**.
   Green LED = done. The controller restarts with the new version.
6. **Test it, then keep it:** after at least 15 seconds, hold **Pad 1 + Pad 4 for 3 seconds**.
   The red LED flashes and stops blinking. **The new version is now kept.**
   - If something is wrong: **just switch it off and on.** The old version comes back.
   - If you never confirm, the old version also comes back the next time you switch on.

## LEDs

| What you see | Meaning |
|---|---|
| Red LED blinking slowly (normal use) | New version not confirmed yet. Hold Pad 1 + Pad 4 for 3 s to keep it |
| Blue blinking slowly (update mode) | Ready, waiting for upload |
| Blue blinking fast | Uploading |
| Green on | Upload worked, restarting |
| Red blinking fast | Upload failed, nothing changed. Reload the page and try again |

## Going back to an older version

In update mode, the page has a **"Go back to previous version"** button (when one exists).
Afterwards, confirm it with Pad 1 + Pad 4 just like a new version.
Only one previous version is kept.

## Rules (so nothing breaks)

- **Never edit `Noise/ota_recovery.cpp`.** It runs update mode and rollback.
  The build refuses to run if it changes.
- Only confirm a version after you have tested it.
- If update mode itself ever stops working, only a computer can fix the controller.

## Testing rollback (do this once, while you still have the Mac)

1. GitHub → **Actions** → **Build firmware** → **Run workflow** → tick **CRASH TEST** → Run.
2. Upload the **CRASH TEST** release file as usual (steps 3–5).
3. It crashes after about 5 seconds and must come back with the old version by itself.
   Check in update mode: "Running now" shows the old version number.

## Controls

- **Slider:** 4 zones = octaves 1–4 (top zone = CC mode if Z4CC is on).
- **Knob:** velocity; while a pad is held, CC 50–61 for that pad.
- **Hold on power-on:** Pad 1–8 = MIDI channel 1–8 · Pad 9 = knob calibration (15 s) · Pad 12 = toggle Z4CC ·
  **Pad 1 + Pad 4 (2 s) = update mode**
- **Hold 4 corners for 3 s:** menu (channel, calibration, Z4CC).

## Technical facts

- ESP32 Arduino core 2.0.17, ESP32 Dev Module, CPU 80 MHz, flash DIO 80 MHz.
- Partition scheme: Minimal SPIFFS (two 1.9 MB app slots, for updates and rollback).
- Update mode and rollback live in `Noise/ota_recovery.cpp`, through the core hooks `initVariant()` and
  `verifyRollbackLater()`. `Noise.ino` is the unchanged Noise 14.2 code.
- The Bluetooth device info still reports "v14.2-REFINED" (set inside `Noise.ino`, left untouched on purpose).
- Originally based on [thisisnoiseinc/NMCode](https://github.com/thisisnoiseinc/NMCode) and neilbags' BLE MIDI example.
