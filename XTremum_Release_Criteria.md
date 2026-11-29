# Taking XTremum out of beta

A release is marked **beta** until every gate below passes. Compiling is never enough on its
own. The point of these gates is that nobody loses data by trusting the label.

Current release: **xtrm-001 (beta)**.

## Gate 1: Build (checked by CI on every push and tag)

The `Build` workflow (`.github/workflows/build.yml`) must pass on the release tag. It checks
that:

- [x] The firmware, updater and all apps build.
- [x] The build leaves no uncommitted changes.
- [x] API versions match between targets.
- [x] The firmware fits in internal flash with the full BLE stack (843,776 B limit).
  xtrm-001: 842,364 B.
- [x] The package contains the full radio stack.
- [x] The package contains BLE, File Manager and Diagnostics, and does not contain `ble_spam`.
- [x] Lint passes: `fbt lint_all` (C, Python and image checks).
- [ ] CI is green on GitHub for the release tag. First run happens on the next push.

## Gate 2: Your own device (the maintainer's daily Flipper)

Run every section of [XTremum_QA_Checklist.md](XTremum_QA_Checklist.md) on a real Flipper
and record pass/fail:

- [ ] Section "Before you flash" done: full SD card copy and qFlipper backup.
- [ ] 1. Install and boot, including the radio stack step.
- [ ] 2. Main menu.
- [ ] 3. BLE section (every entry).
- [ ] 3B. File Manager.
- [ ] 3C. Diagnostics.
- [ ] 4. Momentum features (no regressions).
- [ ] 5. Settings persist across reboot.
- [ ] 6. Updates keep user data. Install the same release a second time on top and check that
  nothing is lost.
- [ ] 7. Rollback to Momentum works, then reinstall XTremum.

Any failure: fix it, tag a new `xtrm-NNN` and start Gate 2 again for the areas the fix touches.

## Gate 3: Upgrade from stock Momentum with real data

This is the path most new users take, and it's where data loss would happen.

- [ ] Start from a stock Momentum release, with a saved main menu layout, keybinds, Bad USB
  scripts, NFC and Sub-GHz files, and Bluetooth pairings.
- [ ] Install XTremum. Everything is still present. Note whether the phone had to be paired
  again, and say so on the site if it did.
- [ ] Any firmware file you had edited is in `/ext/update_backup/`.

## Gate 4: Daily use (soak)

- [ ] 7 days of normal daily use on XTremum.
- [ ] No crashes: Diagnostics → Logs & Crashes shows none, or each one is understood and
  fixed.
- [ ] Diagnostics → Run Full Check shows no Problems.

## Gate 5: Other testers

Beta testers report with the **Test report** issue form.

- [ ] At least 2 test reports from other people, ideally one who upgraded from Momentum and one
  from the official firmware.
- [ ] No open issues labelled `bug` that involve data loss, failed installs or crashes.

## Promoting a release to stable

When all gates pass for a release `xtrm-NNN`, with no code changes since it was tested:

1. On the GitHub release, untick **pre-release** and edit the notes. Remove "Beta" and keep the
   back-up advice.
2. On the site (branch `gh-pages`), change the tag from Beta to Stable and soften the warning
   box to "back up first" advice. Leave the steps and checksum unchanged, because the file is
   the same.
3. In `ReadMe.md`, replace the beta notice with a short "back up your SD card first" note.
4. Update "Current release" at the top of this file.

If a fix was needed, release it as a new beta `xtrm-NNN` and run the gates again for the changed
areas. A stable label only ever goes on a file that was itself tested.
