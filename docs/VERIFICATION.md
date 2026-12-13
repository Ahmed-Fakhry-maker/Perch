# Verification

Perch 1.2, checked on 13 December 2026 on Windows 10 Pro 22H2, 64-bit, with Visual Studio 2022.

## Automated

`.\build.ps1 -Test -Package` and `python tools/verify-portable.py` passed. The suites cover:

| Suite | Covers |
| --- | --- |
| `app_tests` | The real window, notch, cards, tray close and exit, startup entry, overlap at five workspace sizes with and without the date row and a selected task, row buttons, scrolling, themes and motion. With the workspace closed: each of the 29 named features is found by its own name in the notch, the five tools open, settings change in place, and lists, paging, reopening, Delete, Undo and arrow keys work |
| `feature_tests` | Focus intervals, notch priority, feature search, English and Arabic capture, repeats, snooze, Undo, backup, import, CSV and Adhan timing |
| `core_tests` | Task rules, storage, upgrades from versions 1 and 3, refusal of newer databases, daily copies and recovery of a damaged file |
| `calendar_tests` | Google publishing and sign-in, with a fake server |
| `clock_tests` | Google time and Windows correction, with a fake clock |
| `power_tests` | Shutdown scheduling, with a fake Windows call |
| `prayer_tests`, `civil_calendar_tests` | Prayer calculations and Hijri dates |
| `responsive_layout_tests`, `window_layout_tests` | Tool windows at several sizes and 96, 144 and 192 DPI |

`tools/verify-hardening.ps1` confirmed ASLR, DEP, Control Flow Guard and System32-only DLL loading.

## On screen

With disposable data: the notch collapsed, open, capturing, warning about a duplicate, asking for a time, setting up and running focus; reminder cards; the workspace at wide and narrow sizes; and every tool window in the light and dark themes. For 1.2: all features, searching in English and Arabic, the menus and file dialog opened from the notch with the workspace closed, and the new logo from 16 to 256 pixels. Fourteen launches in a row opened the notch, features and stopwatch without a failure. Frames captured during opening and closing showed no flicker or cut-off text.

The app was also stopped by force right after 30 quick additions: all 30 were there on the next start. A deliberately damaged task file was recognized at startup, restored from that day's copy, and kept beside it. A database created by Tandone was upgraded with its tasks intact and a copy kept.

## Measured

Measured on 1.1. Version 1.2 adds no timers or background work.

| Check | Result |
| --- | --- |
| Peak working set while timing the actions below with 10,000 tasks | 21.3 MB (limit 50 MB) |
| Processor use while idle | Under 0.1% of one core |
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
- Publishing to a real Google account from Perch
- Windows 11
