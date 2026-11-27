# XTremum on-device QA checklist

These are the device tests for the XTremum build. They are the checks that can't be
done on the build machine. Tick each box, and for every failure write down what you
saw (screen text, `log` output from the CLI, and the steps that led to it).

Package: `dist/f7-C/flipper-z-f7-update-xtrm-*.tgz`

## Before you flash (protects your data and SD card)

1. **Back up the SD card.** Power the Flipper off, put the card in a PC and copy the whole
   card to a folder. This is the only protection against a card that's already failing.
   If Windows offers to "scan and fix" the card, let it, so you start from a healthy file system.
2. **Charge to at least 50%, and keep USB plugged in for the whole update.** A power cut while
   files are being written is the main way an SD card gets corrupted.
3. **Make sure the card has at least 45 MB free.** The package takes about 13 MB, and unpacking
   it needs about 25 MB on top of that.
4. **Don't unplug or press buttons until the Flipper reboots to the desktop.** The radio stack
   step makes this update take longer than usual (several minutes).

### What the XTremum updater protects
- **Files you edited that came with the firmware** (Sub-GHz settings, infrared remotes, the
  dolphin animation manifest, scripts, NFC dictionaries and so on). The stock updater
  deletes and replaces them. XTremum's updater moves them to `/ext/update_backup/<date_time>/`
  first, with the same folder structure and a `ReadMe.txt`. If a file can't be moved, the update stops
  before deleting anything, and you can choose Retry or Cancel (Cancel boots normally with your files untouched).
  Apps (`.fap`) are not kept, because they're rebuilt for every firmware.
- **Your own files** (anything that didn't come with the firmware: your captures, dumps, scripts,
  pairings, apps_data, asset packs) are never touched by the updater.
- **Later updates** from XTremum refuse to start when the battery is under 20% (without USB) or
  the SD card doesn't have enough free space. This doesn't apply to the first install, because
  your current Momentum firmware runs that check.
- **Bluetooth pairings** move to the new radio stack. The previous copy is also kept in the
  update folder's `int` backup. If a paired device won't reconnect, unpair it and pair it again.

Before you start testing:
- Have a phone with **nRF Connect** (or a similar BLE scanner) installed, plus one or
  two other BLE devices nearby (earbuds, a watch, another phone).
- Optional: connect qFlipper or `minicom`/PuTTY to the USB CLI and run `log` to watch
  the logs while you test.

## 1. Install and boot

| # | Step | Expected | Pass |
|---|------|----------|------|
| 1.1 | Starting from stock Momentum with your normal data, install the `.tgz` with qFlipper "Install from file" (or copy the extracted folder to `/ext/update/` and run `update.fuf` from Archive) | The updater shows the XTremum logo and runs the radio-stack step (it takes longer than a normal update) | [ ] |
| 1.2 | Wait for it to finish | The device reboots to the desktop with no crash or "Furi check" screen | [ ] |
| 1.3 | Settings > About, then page through to the firmware page | The version shows `xtrm-...` and the firmware name/origin shows XTremum | [ ] |
| 1.4 | In the CLI, run `info device` | `radio.stack.type` is `1` (BLE full stack, the light stack is `3`); `firmware.origin.fork` is `XTremum` | [ ] |
| 1.5 | Reboot twice | It boots normally each time | [ ] |

## 2. Main menu

| # | Step | Expected | Pass |
|---|------|----------|------|
| 2.1 | Open the main menu | There is a **BLE** entry with an animated Bluetooth icon, directly after **Bad USB**. No "Bad KB" entry | [ ] |
| 2.2 | Your old custom menu order (if you had one) | It is kept, with "Bad KB" renamed to "Bad USB" and "BLE" inserted after it | [ ] |
| 2.3 | The last items | **XTremum** (X icon) then **Settings** | [ ] |
| 2.4 | XTremum app > Interface > Mainmenu: edit the menu, save, reboot | The order is kept and BLE stays | [ ] |

## 3. BLE section (every entry)

| # | Step | Expected | Pass |
|---|------|----------|------|
| 3.1 | BLE > BLE Scanner | "Scanning..." header, cyan LED blink, nearby devices show up within a few seconds with their RSSI | [ ] |
| 3.2 | Move a device closer and further away | Its RSSI changes; the list re-sorts and the cursor stays on the same device | [ ] |
| 3.3 | Wait for the scan time (default 1 min) | The scan stops with a short vibration; the header shows "Stopped" and `[>] Scan` | [ ] |
| 3.4 | Press Right | A new scan starts | [ ] |
| 3.5 | Select a device with OK | Device Information opens: name (if any), MAC, address type, RSSI/max, adv type, connectable, advertising data with decoded fields and raw hex | [ ] |
| 3.6 | Press Back on the scanner | The scan stops and the LED blink stops | [ ] |
| 3.7 | BLE > BLE Device Information (after a scan) | Lists the devices found by RSSI; selecting one shows its details; "Refresh" updates them | [ ] |
| 3.8 | BLE > BLE Device Information right after the app starts with no scan yet | It shows "No devices yet" with a Scan button, which starts the scanner | [ ] |
| 3.9 | BLE > BLE Settings > Scan Mode: Active, then scan again and open a phone or earbud | The "Scan response" section has data for at least some devices | [ ] |
| 3.10 | BLE Settings > Min RSSI -70, Unnamed: Hide, Sort By: Name | The scanner list follows these filters and the sort order | [ ] |
| 3.11 | BLE Settings > Radio Stack | It shows "Full" and a version | [ ] |
| 3.12 | BLE Settings > Bluetooth OFF, then check Settings > Bluetooth | Both show OFF; the phone app can't connect. Turn it back ON | [ ] |
| 3.13 | BLE Settings > Unpair All Devices > confirm | Pairings are removed (the same as Settings > Bluetooth > Forget all) | [ ] |
| 3.14 | BLE > BLE Spam > Type: Device Name, name "XTRM-TEST", Start Advertising | The "Advertising" screen shows the address, interval and countdown; nRF Connect shows "XTRM-TEST" | [ ] |
| 3.15 | Repeat with iBeacon, Eddystone URL (e.g. `https://example.com`) and Mfg Data | nRF Connect decodes each type correctly (iBeacon UUID/major/minor, Eddystone URL, company 0xFFFF) | [ ] |
| 3.16 | Let the Auto Stop timer run out | Advertising stops by itself and nRF Connect stops seeing it | [ ] |
| 3.17 | Press Stop / Back while advertising | It stops right away | [ ] |
| 3.18 | Enter an invalid or too-long URL | The text input stays open with "URL too long/invalid" | [ ] |
| 3.19 | While advertising, the phone app connection still works | The Flipper mobile app stays connected (or reconnects) | [ ] |

## 4. Momentum features (regressions)

| # | Area | Quick test | Pass |
|---|------|-----------|------|
| 4.1 | Sub-GHz | Read a remote / play a saved file | [ ] |
| 4.2 | 125 kHz RFID | Read a card | [ ] |
| 4.3 | NFC | Read a card, open a saved file | [ ] |
| 4.4 | Infrared | Send a saved remote / universal remote | [ ] |
| 4.5 | GPIO, iButton, U2F | Open each; U2F registers on a test site | [ ] |
| 4.6 | Bad USB (USB) | Run a script from `/ext/badusb` on a PC | [ ] |
| 4.7 | Bad USB (Bluetooth) | Switch the connection to BT; the PC pairs (the device name now starts with "BadUSB"); the script runs; an **existing** pairing from Momentum still connects | [ ] |
| 4.8 | Archive | The tabs include "Bad USB"; opening a script from Archive launches Bad USB | [ ] |
| 4.9 | XTremum app | Every page opens (Interface, Protocols, Misc...); the asset pack can be changed and applies after reboot | [ ] |
| 4.10 | Lock menu | Desktop > Up > the XTremum shortcut opens the XTremum app | [ ] |
| 4.11 | Desktop keybinds | Custom keybinds you set on Momentum still work (including any that pointed at "Bad KB"/"Momentum") | [ ] |
| 4.12 | Mobile app over Bluetooth | Connects, file browser works | [ ] |
| 4.13 | qFlipper over USB | Connects, screen streaming and file manager work | [ ] |
| 4.14 | Apps menu | External apps (Games, Tools, GPIO, Bluetooth...) open; **no "BLE Spam" app from Momentum** in Apps > Bluetooth | [ ] |

## 5. Settings persist across reboot

| # | Change | After reboot | Pass |
|---|--------|--------------|------|
| 5.1 | All BLE Settings values changed | Kept | [ ] |
| 5.2 | BLE Spam last-used config | Note: the beacon config is **not** saved between app launches (it starts from the defaults each time) | info |
| 5.3 | Main menu order | Kept | [ ] |
| 5.4 | Bluetooth on/off | Kept | [ ] |
| 5.5 | Bad USB settings (layout, connection type) | Kept | [ ] |
| 5.6 | XTremum app settings | Kept | [ ] |

## 6. Updates keep user data

| # | Step | Expected | Pass |
|---|------|----------|------|
| 6.1 | After 1.1 | Bad USB scripts, NFC/Sub-GHz/IR files, apps_data, asset packs and BT pairings are still on the device | [ ] |
| 6.2 | Install the same (or a newer) XTremum `.tgz` on top | Everything is still there, and the radio stack step is skipped or quick (already full) | [ ] |
| 6.3 | Before 6.2, add one line to `/ext/badusb/Demos/demo_android.txt` (a firmware-supplied file) | The update shows "Saving edited files". Afterwards, your edited copy is in `/ext/update_backup/<date_time>/badusb/Demos/demo_android.txt` next to a `ReadMe.txt`, and the original is back in `badusb/Demos` | [ ] |
| 6.4 | On battery under 20% (USB unplugged), start an XTremum update from Archive | It refuses with "Battery low: charge to 20% or plug in USB" and nothing changes | [ ] |

## 7. Rollback

| # | Step | Expected | Pass |
|---|------|----------|------|
| 7.1 | Install a stock Momentum `.tgz` | The light stack is reinstalled; the device boots into Momentum | [ ] |
| 7.2 | Momentum's main menu | Momentum reads Version 2 menu files as "unknown" and falls back to its default menu. Your data files are untouched | info |

## Reporting

For each failed row, send the row number, what you saw, and the CLI `log` lines
from around the failure.
