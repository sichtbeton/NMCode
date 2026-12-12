# One-time USB flash with a Mac

You do this **once**. After that, all updates go over Wi-Fi from the iPad or iPhone.
Your saved settings (MIDI channel, knob calibration, Z4CC) reset to defaults. Set them again afterwards.

## Before the day: check the Mac (2 minutes)

1. Apple menu → **About This Mac**: note the macOS version.
2. Open **Chrome** → menu → **Help → About Google Chrome**: note the version.
3. Plug in the USB-to-TTL adapter, open https://espressif.github.io/esptool-js/ in Chrome, click **Connect**.
   A port named like `cu.usbserial…`, `cu.wchusbserial…` or `cu.SLAB_USBtoUART` must appear in the list.
   If the list is empty, the Mac has no driver for the adapter. Stop and ask for help.

You need **Chrome 89 or newer**. Safari does not work.

## What you need

- The Mac with Chrome and internet
- The USB-to-TTL adapter and its wires
- One extra wire for BOOT

## 1. Download the file (on the Mac)

On github.com, open this repository → **Releases** → newest version →
download **`noise-<number>-factory-usb-only.bin`** (not the "ota-update" file).

## 2. Wire it up (controller switched off)

![Flashing pins](flashing-pins.png)

| Adapter | Controller pin |
|---|---|
| GND | GND |
| 3V3 (3.3 V, **not 5 V**) | 3V3 |
| TX | RX |
| RX | TX |

Then connect the controller's **BOOT** pin to **GND** with the extra wire.

## 3. Start in flashing mode

Plug the adapter into the Mac **while BOOT is connected to GND**.
(If the controller is already powered: touch **EN** to **GND** briefly while BOOT is on GND.)

## 4. Flash

1. Chrome → https://espressif.github.io/esptool-js/
2. Baudrate: **115200** → **Connect** → choose the port → **Connect**.
   The page shows "Chip is ESP32…".
3. **Flash Address: `0x0`**. The box is pre-filled with `0x1000`: **delete that and type `0x0`**. Wrong address = "flash read err, 1000" and the controller does not start.
   Choose the **`noise-<number>-factory-usb-only.bin`** file.
4. Click **Program** and wait until it says it is done (a few minutes).

If connecting fails: check that TX/RX are crossed, BOOT is on GND, then unplug and plug the adapter in again.

## 5. Start it normally

1. Remove the BOOT wire.
2. Unplug the adapter and plug it in again (or touch EN to GND briefly).
3. The controller starts as usual and shows up as **NMSVE** over Bluetooth.

## 6. Before you give the Mac back: test the wireless update

Follow the iPad steps in the main README:

1. Do one normal wireless update, and confirm it with Pad 1 + Pad 4.
2. Do the **CRASH TEST** update. The old version must come back by itself.

When both work, you never need the cables again.

## If something goes wrong: go back to Noise 14.2

If Noise 15 does not work after flashing, put the original back while the Mac is still there:

1. **Releases** → **Noise 14.2 - original (USB restore only)** → download **`noise-14.2-factory-usb-only.bin`**.
2. Do steps 2–5 above again with that file (Flash Address `0x0`).

The controller is then exactly like before (settings reset to defaults).
Noise 14.2 has no wireless update, so this only works with the cable.
