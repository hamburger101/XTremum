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
| 2.5 | Look after BLE | **File Manager** (folder icon) comes right after **BLE**, also in an older custom menu order | [ ] |
| 2.6 | Look after File Manager | **Diagnostics** (small screen with a pulse line) comes right after **File Manager**, also in an older custom menu order | [ ] |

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

## 3B. File Manager

Use a few test files you don't mind losing (for example, copy `/ext/infrared` into a new
folder first and do the destructive tests there).

| # | Step | Expected | Pass |
|---|------|----------|------|
| F.1 | Open File Manager | A black path bar shows `SD`. Folders come first with folder icons, then files with type icons and their size on the right | [ ] |
| F.2 | OK on a folder, then Back (or OK on `..`) | The bar shows `SD > subghz`; a `..` row is at the top. Back returns with the cursor on the folder you came from | [ ] |
| F.3 | OK on a `.sub` or `.txt` file; then on a `.fap` | A text preview opens; for the `.fap`, a hex dump | [ ] |
| F.4 | Hold OK on a `.sub` > **Open in Sub-GHz**, then leave Sub-GHz | Sub-GHz opens that file. When you leave it, File Manager opens again with the file selected | [ ] |
| F.5 | Hold OK > **Info** on a file, then on a folder | File: type, extension, size, modified date, folder. Folder: a short "Measuring" screen, then the file/folder count and total size | [ ] |
| F.6 | Left > **New Folder**: try `a/b`, then `..`, then an existing name, then `Test` | The first three are refused with a reason; `Test` is created and selected | [ ] |
| F.7 | Hold OK > **Rename** a file; then rename `abc.txt` to `ABC.txt` | Both renames work | [ ] |
| F.8 | Hold OK > **Copy** on a file, Left > **Paste 1 item here** in the same folder | A copy called `name (1).ext` appears; the original is unchanged | [ ] |
| F.9 | Press Right on 3 items, then hold OK | A bar marks each item and the path bar shows `[3]`. The menu says "3 selected"; Copy, open another folder, Left > Paste 3 items here: a progress bar, then all 3 are there | [ ] |
| F.10 | Hold OK > **Cut (Move)**, open another folder, Left > **Move 1 item here** | The item moves; if it was in Favorites or Recent Files, the entry follows it | [ ] |
| F.11 | Copy a big folder (a few MB) and press Back during the progress bar | "Stopping safely...", then "Stopped after ... Partial copies removed." No half-copied folder is left; the original is unchanged | [ ] |
| F.12 | Copy a folder, open that folder, Left > Paste | "Can't copy into itself"; nothing is created | [ ] |
| F.13 | Hold OK > **Delete** > Cancel; then Delete > Delete | Cancel keeps it. Delete removes it (a folder with everything inside) and the cursor stays nearby | [ ] |
| F.14 | Left > **Search Here**, type part of a file name | Results show `"text": N` in the path bar. OK jumps to the file in its folder; Back returns to the folder | [ ] |
| F.15 | Hold OK > **Add to Favorites** (a file and a folder); Left > **Add Folder to Favorites**; Left > **Favorites** | All are listed (folders end with `/`) and selecting one jumps there | [ ] |
| F.16 | Left > **Recent Files** after previews / Open in app | Newest first; **Clear List** empties it (files stay) | [ ] |
| F.17 | Left > **Storage Usage**, then OK | The bar and Used/Free match qFlipper. OK reads the card and lists the biggest folders first with bars | [ ] |
| F.18 | Left > **Sort & View**: Size, Descending; then Date; then Type; Hidden Files: Show | The list re-sorts each time (folders stay first). Hidden files (starting with `.`) appear. After closing and reopening, the settings and the last folder are kept | [ ] |
| F.19 | Hold Back | The app closes | [ ] |
| F.20 | Open File Manager with no SD card inserted | "No SD Card" message, OK closes the app | [ ] |
| F.21 | Archive still works (Desktop > Down) | Unchanged | [ ] |

## 3C. Diagnostics

Nothing here changes your files: the only writes are a temporary 32 KB test file (removed
right away), `/ext/apps_data/diagnostics/history.txt` and new reports in `/ext/diagnostics/`.

| # | Step | Expected | Pass |
|---|------|----------|------|
| D.1 | Open **Diagnostics** > **Device Overview** | Status OK (or the issues listed), uptime counting every second, clock, battery %, health, free RAM, SD free, radio core running / Full stack. Scroll down: firmware XTremum + commit, hardware model, version, region, display, BLE MAC | [ ] |
| D.2 | Compare with qFlipper / Settings > About | Firmware version, battery %, hardware version and BLE MAC match | [ ] |
| D.3 | **Storage**, then OK | Size / used / free match qFlipper; card maker, product, serial shown. OK: spinner, then "Read test OK, Write test OK" and two speeds. No `.write_test.tmp` is left in `/ext/apps_data/diagnostics/` | [ ] |
| D.4 | **Storage** with no SD card | "Not inserted or not mounted", no crash | [ ] |
| D.5 | **Memory**, wait 30 s | Total / used / free / lowest / largest block; the graph fills from the right every second; thread list with stack left (a "!" only if a thread is nearly out) | [ ] |
| D.6 | **System**, then OK | Firmware, radio stack + FUS versions, debug / heap trace / log level match Settings > System. OK: "Flash CRC32 ..." and "no reference yet" (first time) | [ ] |
| D.7 | **Logs & Crashes** | "None saved" on a device that hasn't crashed since this build. Logged errors/warnings only from this session | [ ] |
| D.8 | (Optional) Force a crash some other way you trust, close the "Flipper crashed" screen, open Logs & Crashes | The crash is listed with date, build and message (`/ext/.int/crash_log.txt`) | [ ] |
| D.9 | **Hardware Tests > Display**: Left/Right through all 9 patterns, OK once, Back | Each pattern fills the whole screen cleanly; its name shows briefly. OK turns the backlight off for 1 s. Back asks "Did every pattern look right?"; Yes shows "Display (passed)" | [ ] |
| D.10 | **Buttons**: press all 6, then hold Back | Each button highlights while held and gets a double frame once seen; "All buttons work!" after the 6th; holding Back exits and the menu shows "Buttons (passed)". Exiting early asks whether you pressed them all | [ ] |
| D.11 | **Vibration** | 0.5 s vibration even with vibration turned off in settings; Again repeats; Yes/No recorded | [ ] |
| D.12 | **Speaker** | Three short, quiet tones (30%), also in Stealth mode | [ ] |
| D.13 | **LED & Backlight** | LED red, green, blue, then the screen blinks once | [ ] |
| D.14 | **Battery & Charging** with and without USB | Charge, health, voltage, current (negative on battery, positive while charging), temperature, capacities; USB voltage and "charging"/"charged" when plugged in | [ ] |
| D.15 | **GPIO Status**, then plug in a module (e.g. Wi-Fi board) or run a GPIO app first and come back | Unused pins show "off (analog)"; nothing connected reacts; pins an app set up show their mode and level. 5V pin follows the GPIO 5V setting | [ ] |
| D.16 | **Hardware Tests > Self-Test** | Spinner (about 2 s), then a list: FAIL/WARN first, N/A items (Sub-GHz, IR, RFID, iButton, cycle count, untested manual tests) clearly marked, OK items last. Selecting one explains it | [ ] |
| D.17 | **Run Full Check**, then **Save Report to SD** | "Report saved: /ext/diagnostics/report_....txt". Open it in qFlipper: summary, problems/warnings with why and fix, N/A list, passed list, all pages, crashes, device info | [ ] |
| D.18 | Run Full Check twice, then **System** > OK | "Same as <date>" (fingerprint matches the earlier check of this build) | [ ] |
| D.19 | **Check History** | One line per Full Check, newest first; selecting shows build, CRC, RAM, SD, battery | [ ] |
| D.20 | Back out of every screen, hold Back on the main list | No crash, the app closes; LED/vibration/sound are off | [ ] |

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
| 5.7 | File Manager sort / hidden files, favorites, recent files | Kept (stored in `/ext/apps_data/file_manager/`) | [ ] |
| 5.8 | Diagnostics Check History and saved reports | Kept (`/ext/apps_data/diagnostics/`, `/ext/diagnostics/`) | [ ] |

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
