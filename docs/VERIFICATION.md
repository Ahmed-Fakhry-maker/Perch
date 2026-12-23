# Verification

Perch 2.0, checked on 13 December 2026 on Windows 10 Pro 22H2, 64-bit, with Visual Studio 2022.

## Automated

`.\build.ps1 -Test -Package` and `python tools/verify-portable.py` passed. The suites cover:

| Suite | Covers |
| --- | --- |
| `app_tests` | The real app with no window but the notch: capture, duplicates, focus, lists, paging, the long list and Undo; the editor creating, scheduling, changing, deleting and protecting unsaved work, with one Undo for all fields; each of the 29 named features found by its own name; all five tools opening inside the notch, fitting it and returning; every match of a search; hiding the notch and reopening it from the tray; cards, themes, motion, startup entry and exit |
| `feature_tests` | Focus intervals, notch priority, feature search, English and Arabic capture, repeats, snooze, Undo, backup, import, CSV and Adhan timing |
| `core_tests` | Task rules, storage, upgrades from versions 1 and 3, refusal of newer databases, daily copies and recovery of a damaged file |
| `clock_tests` | Google time and Windows correction, with a fake clock |
| `power_tests` | Shutdown scheduling, with a fake Windows call |
| `prayer_tests`, `civil_calendar_tests` | Prayer calculations and Hijri dates |
| `responsive_layout_tests`, `window_layout_tests` | Every tool panel and the editor at five sizes, and the shared layout at 96, 144 and 192 DPI |

`tools/verify-hardening.ps1` confirmed ASLR, DEP, Control Flow Guard and System32-only DLL loading.

## Installer and website

Checked on 14 December 2026 on the same computer, for one Windows user.

- `tools/verify-installer.py` installed Perch without an administrator and found the desktop and Start menu icons. It opened the icon's program with disposable data, updated it while it was open, and uninstalled it. Uninstalling was refused while Perch was open. The test task was kept throughout, and the real tasks and startup setting did not change.
- `tools/verify-website.py` found every local file, and the same structure in English and Arabic.
- In a browser at 375, 1000 and 1280 pixels: no sideways scrolling, the Arabic page runs from right to left, and the phone message appears only away from Windows.
- The page works with the security headers in `firebase.json`. The Firebase emulator did not send those headers, so check them once the site is online.

Not checked: the installer clicked through by hand, the SmartScreen warning on a downloaded file, an update from an older published version, and the public download link, which needs a published release.

## On screen

With disposable data, for 2.0: the notch collapsed and open, the long list, capture, features, search, the editor with and without a date, the calendar opened from the editor, every tool in both themes, the About and exit sheets, and the warning about unsaved changes. With a real mouse and keyboard: opening, typing, Tab order, drop-down lists, saving with Ctrl+S, pinning, clicking elsewhere and returning to unsaved work. Fourteen launches in a row opened the notch, features and stopwatch without a failure.

Checked on earlier versions and not changed since: reminder cards, and opening and closing without flicker or cut-off text.

The app was also stopped by force right after 30 quick additions: all 30 were there on the next start. A deliberately damaged task file was recognized at startup, restored from that day's copy, and kept beside it. A database created by Tandone was upgraded with its tasks intact and a copy kept.

With disposable data on a separate Windows desktop, for the media display: a playing file showed its title, time played and length, and clicking it paused and resumed it. The closed notch hid within 0.3 seconds of a window being maximized and returned as quickly. Working set stayed under 32 MB, with about 0.6% of one core or less. Microsoft Edge was read, paused and resumed the same way, and its own maximized window hid the notch. With the notch hidden, a finished focus session showed its card. Not checked: other browsers and players, and the card before a scheduled shutdown.

Since then the closed notch no longer hides for maximized windows. With disposable data and real pointer and key input: a Ctrl tap with the pointer on the notch made it see-through, a plain click then reached the window underneath, and the notch was solid and opened with a click after the pointer had left and returned. Not checked: an app running as administrator underneath.

Full-screen apps no longer hide it either. With disposable data over a topmost full-screen test window: the notch was back on top within 2.5 seconds of being covered, a Ctrl tap let a click reach that window, the notch was solid again after the pointer left, and an opened notch collapsed on an outside click and stayed visible. Not checked: real video players and games, and the shutdown card while the notch is turned off.

The moving logo, with disposable data: the bird flew in the notch and in the tray without any input, window handles did not grow over 25 seconds, and Perch closed normally. The website's bird moved in Chromium on both pages under the headers in `firebase.json`, with no console errors. Not checked: high contrast, battery saver, the lock screen and full-screen apps, where the bird should rest.

## Measured

Working set in 2.0 with the editor and features opened: 19 MB, 20 MB at its peak. The rest was measured on 1.1; later versions add no timers or background work, except the logo's flight. Rows about scrolling and resizing the old window no longer apply.

| Check | Result |
| --- | --- |
| Peak working set while timing the actions below with 10,000 tasks | 21.3 MB (limit 50 MB) |
| Processor use while idle, before the logo moved | Under 0.1% of one core |
| Processor use while idle, with the logo flying every 4.2 seconds | About 0.5% of one core |
| Processor use with a focus session | About 0.1% of one core |

Compared with 1.0 on the same computer, with 10,000 tasks. Other programs were busy, so single runs vary:

| Action | 1.0 | 1.1 |
| --- | --- | --- |
| Notch opening or closing | 15 to 40 ms between frames | 17 ms between frames, the 60 Hz display's own rate |
| Wheel scrolling | One jump | About 10 frames |
| Marking a task important, median | 37 to 345 ms | 27 to 32 ms |
| Marking a task important, slowest of nine | 149 to 1,231 ms | 49 to 161 ms |
| Completing a task, median | 36 to 152 ms | 29 to 34 ms |
| One step of resizing the window, median | 47 to 68 ms | 34 to 44 ms |

## Not checked

- Narrator, high contrast and reduced motion by hand
- Several monitors, mixed scaling, other taskbar positions and full-screen games
- Real sleep and resume, which are covered only by simulated clocks
- The global shortcut pressed on a physical keyboard
- Windows 11
