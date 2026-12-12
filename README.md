# NMSVE – Noise Machine (Straight Vibing Edition)

Firmware for the NMSVE BLE MIDI controller, version **Noise_14 (v14.2.0)**,
with **wireless updates from iPad or iPhone** and **automatic rollback**.

- Code: [`Noise_14/Noise_14.ino`](Noise_14/Noise_14.ino)
- One-time USB flash with a Mac: [`docs/MAC-FLASHING.md`](docs/MAC-FLASHING.md)
- Old code from before Noise_14: [`archive/`](archive/) (kept, not used)

Every change you save on GitHub is built in the cloud automatically (about 5 minutes).
The finished files appear under **Releases** (right side of the repository page).

## Update from the iPad or iPhone

1. **Change the code:** open `Noise_14/Noise_14.ino` on github.com, tap the pencil, edit, tap **Commit changes**.
2. **Wait about 5 minutes**, then open **Releases** and tap the newest build.
   Download **`nmsve-ota-….bin`** (NOT the "factory" file). It goes to Files → Downloads.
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

- **Never edit `Noise_14/ota_recovery.cpp`.** It runs update mode and rollback.
  The build refuses to run if it changes.
- Only confirm a version after you have tested it.
- If update mode itself ever stops working, only a computer can fix the controller.

## Testing rollback (do this once, while you still have the Mac)

1. GitHub → **Actions** → **Build firmware** → **Run workflow** → tick **CRASH TEST** → Run.
2. Upload the **CRASH TEST** release file as usual (steps 3–5).
3. It crashes after about 5 seconds and must come back with the old version by itself.
   Check in update mode: "Running now" shows the old build name.

## Controls (Noise_14)

- **Slider:** 4 zones = octaves 1–4 (top zone = CC mode if Z4CC is on).
- **Knob:** velocity; while a pad is held, CC 50–61 for that pad.
- **Hold on power-on:** Pad 1–8 = MIDI channel 1–8 · Pad 9 = knob calibration (15 s) · Pad 12 = toggle Z4CC ·
  **Pad 1 + Pad 4 (2 s) = update mode**
- **Hold 4 corners for 3 s:** menu (channel, calibration, Z4CC).

## Technical facts

- ESP32 Arduino core 2.0.17, ESP32 Dev Module, CPU 80 MHz, flash DIO 80 MHz.
- Partition scheme: Minimal SPIFFS (two 1.9 MB app slots, for updates and rollback).
- Update mode and rollback live in `ota_recovery.cpp`, through the core hooks `initVariant()` and
  `verifyRollbackLater()`. `Noise_14.ino` is unchanged from v14.2.0.
- Originally based on [thisisnoiseinc/NMCode](https://github.com/thisisnoiseinc/NMCode) and neilbags' BLE MIDI example.
