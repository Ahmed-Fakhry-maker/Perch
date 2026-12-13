# Verification

Perch 1.0, checked on 13 December 2026 on Windows 10 Pro 22H2, 64-bit, with Visual Studio 2022.

## Automated

`.\build.ps1 -Test -Package` and `python tools/verify-portable.py` passed. The suites cover:

| Suite | Covers |
| --- | --- |
| `app_tests` | The real window, notch, cards, tray close and exit, startup entry, and overlap at four workspace sizes |
| `feature_tests` | Focus intervals, notch priority, English and Arabic capture, repeats, snooze, Undo, backup, import, CSV and Adhan timing |
| `core_tests` | Task rules, storage, upgrades from versions 1 and 3, and refusal of newer databases |
| `calendar_tests` | Google publishing and sign-in, with a fake server |
| `clock_tests` | Google time and Windows correction, with a fake clock |
| `power_tests` | Shutdown scheduling, with a fake Windows call |
| `prayer_tests`, `civil_calendar_tests` | Prayer calculations and Hijri dates |
| `responsive_layout_tests`, `window_layout_tests` | Tool windows at several sizes and 96, 144 and 192 DPI |

`tools/verify-hardening.ps1` confirmed ASLR, DEP, Control Flow Guard and System32-only DLL loading.

## On screen

With disposable data: the notch collapsed, open, capturing, warning about a duplicate, asking for a time, setting up and running focus; reminder cards; and the workspace at wide and narrow sizes. A database created by Tandone was upgraded with its tasks intact and a copy kept.

## Measured

| Check | Result |
| --- | --- |
| Peak working set with 10,000 tasks and 60 cycles of open, add, collapse, resize and close | 20.4 MB (limit 50 MB) |
| Processor use while idle | Under 0.1% of one core |
| Processor use with a focus session | About 0.3% of one core |

## Not checked

- Narrator, high contrast and reduced motion by hand
- Several monitors, mixed scaling, other taskbar positions and full-screen games
- Real sleep and resume, which are covered only by simulated clocks
- The global shortcut pressed on a physical keyboard
- Publishing to a real Google account from Perch
- Windows 11
