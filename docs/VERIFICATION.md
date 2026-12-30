# Verification

Perch 2.0, checked on 13 December 2026 on Windows 10 Pro 22H2, 64-bit, with Visual Studio 2022. The notch was rebuilt since then: see [Compact notch](#compact-notch), which replaces the older notes about how it looks and its size.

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
| `window_layout_tests` | The calendar, stopwatch, power schedule, prayer times and the editor at several widths |

`tools/verify-hardening.ps1` confirmed ASLR, DEP, Control Flow Guard and System32-only DLL loading.

## Installer and website

Checked on 14 December 2026 on the same computer, for one Windows user.

- `tools/verify-installer.py` installed Perch without an administrator and found the desktop and Start menu icons. It opened the icon's program with disposable data, updated it while it was open, and uninstalled it. Uninstalling was refused while Perch was open. The test task was kept throughout, and the real tasks and startup setting did not change.
- `tools/verify-website.py` found every local file, and the same structure in English and Arabic.
- In a browser at 375, 1000 and 1280 pixels: no sideways scrolling, the Arabic page runs from right to left, and the phone message appears only away from Windows.
- The page works with the security headers in `firebase.json`. The live site sends them, checked on 23 December 2026; the Firebase emulator does not.

Not checked: the installer clicked through by hand, the SmartScreen warning on a downloaded file, and an update from an older published version. The public download link was checked on 23 December 2026: the website's button downloads the same `PerchSetup.exe` as the 2.0.0 release.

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

## New tools

Checked on 23 December 2026 on the same computer with `.\build.ps1 -Test`, before their release.

| Suite | Covers |
| --- | --- |
| `companion_app_tests` | Every new tool in the real notch: found by its name, opened, fitting the notch and closed again, with its switches saved. Stand-ins take the place of everything that would change Windows. With every tool opened, the peak working set was 34.9 MB and 35.7 MB in two runs (limit 50 MB) |
| `prayer_extras_tests`, `timers_tests` | New prayer methods, Ramadan, the prayer log, tasbih and adhkar; timers, water reminders, keeping awake and week numbers, with a fake clock |
| `system_tests`, `sound_tests`, `quick_tests` | Readings and battery notices, with one real reading that changes nothing; app names for the privacy dot, and the registry watch on a disposable key; stand-in sound, brightness and radios |
| `clipboard_tests`, `ocr_tests` | Clipboard history with a stand-in clipboard, download notices in a temporary folder, and Windows text recognition reading a picture drawn by the test |
| `weather_tests`, `lyrics_tests` | Saved answers from Open-Meteo and LRCLIB, and timed lyrics, without the network |
| `dock_tests` | Which windows the dock shows, kept programs and their order, stepping aside, coming back from the bottom edge and the taskbar guard, with stand-in windows and a stand-in taskbar |
| `icon_tests` | The new tools' icons with main's: each draws and stays inside its square at the sizes Perch uses |

One live request each, with test values, reached Open-Meteo for the weather in Cairo and LRCLIB for the timed lyrics of a public-domain hymn, and Perch read both answers.

With fresh disposable data on a separate Windows desktop, beside main's build of 22 December started the same way. Processor use is from two runs, of 90 seconds and four minutes:

| Check | main | With the new tools |
| --- | --- | --- |
| Peak working set, default settings | 29.4 MB | 33.3 MB |
| Peak working set with the dock, five kept programs and the bird | | 40.3 MB |
| Processor use while idle, default settings | 0.07% to 0.12% of one core | 0.04% to 0.12% |
| Processor use while idle with the dock | | 0.22% to 0.24% |

Before these runs, the privacy dot read Windows' record of apps using the microphone and camera every two seconds, which cost up to 0.5% of one core. Perch now reads it only when Windows says it changed.

Not checked: the dock with real windows and previews, and hiding the real taskbar, by hand; real changes to the volume, microphone, brightness, Wi-Fi and Bluetooth, which tests make only to stand-ins; and the privacy dot with a real app using the microphone or camera.

## Compact notch

Checked on 23 December 2026 on the same computer, before its release. The database is unchanged, so there is no migration.

| Suite | Covers |
| --- | --- |
| `app_tests`, `companion_app_tests` | Every screen in the real notch: reached from its category, its tabs and the search, the same height everywhere, with nothing cut off or overlapping. The settings screens change what they show, the question before exiting names what would stop, and the tray menu works |
| `compact_layout_tests`, `compact_parts_tests` | The sizes on normal, short and narrow screens, tabs, pages and tracks; each part with its name, keyboard use and drawing in dark, light and high-contrast colors |

With `PERCH_LOOKS` set, the first two suites also showed each screen in both themes at 100, 125, 150 and 200%, and checked that everything fits. The pictures were compared by eye with the design.

High contrast was checked the same way with a test copy that always uses the Windows system colors, at 125%. The Windows setting itself was not changed. With every tool opened, the peak working set was 28.6 MB (limit 50 MB).

The website shows the new notch. In a browser at eight widths from 320 to 1920 pixels, in English and Arabic: every picture loads, nothing scrolls sideways except the pictures on a phone, and the console has no errors.

On 24 December 2026 the published 2.0.0 installer was updated to 2.1.0 while Perch was open, with disposable data: it closed, was replaced and opened again, and the tasks were unchanged.

Not checked: the new notch with a real mouse and keyboard over a full day, a screen narrower than 830 pixels by hand, and Narrator.

## Dock gestures, hover, the bird on the dock and settings in backups

Checked on 30 December 2026 on the same computer, with a copy of Perch built from the source and disposable data. Not released yet.

| Suite | Covers |
| --- | --- |
| `dock_tests` | The wheel over a program goes through its windows in a steady order and back, and a program in the background brings its front window first |
| `app_tests` | **Open on hover** in Settings > Notch, saved and found by search; a backup's settings file beside it; settings brought back take the place of `settings.ini` once, and the replaced ones are kept |
| `companion_app_tests` | **Sit on the dock** in the bird's settings, remembered, with a picture of the bird on the dock |

By hand, with a script moving the real pointer:

- **Open on hover.** The closed notch was still closed 150 ms after the pointer came to rest on it, open by 700 ms, still open 250 ms after the pointer left, and closed by one second.
- **The wheel over the dock.** With two Notepad windows open, each turn brought the other window to the front, and turning back returned.
- **Right-click on the dock's empty end.** The menu had **Dock settings** and **Exit Perch**. The first opened the Dock settings in the notch; the second closed Perch.
- **Dragging the bird.** From the closed notch, the bird followed the pointer down and landed on the dock's left end, and the notch showed Perch's mark again. Dragged from the dock to the top of the screen, it went back to the notch. Both were remembered.
- **Settings in a backup.** **Back up tasks** saved `b.settings.ini` beside `b.db`. After switching to Light, **Import tasks** with that file asked whether to bring the settings back. After a restart the theme was Dark again, and the Light settings were in `settings-before-restore.ini`.

The whole pass, A to Z, is in [Test scenario](TEST_SCENARIO.md). All 26 steps passed.

Not checked: the drag with a real mouse, a touch screen or pen, several screens, and hover while a full-screen app is in front.

## Not checked

- Narrator, the real Windows high contrast setting and reduced motion by hand
- Several monitors, mixed scaling, other taskbar positions and full-screen games
- Real sleep and resume, which are covered only by simulated clocks
- The global shortcut pressed on a physical keyboard
- Windows 11
