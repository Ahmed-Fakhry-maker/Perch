# Desktop architecture

## Decision

Use a native C++/Win32 executable with Windows GDI/GDI+ rendering, system controls, and the Windows SQLite system component. The primary constraint is a measured 50 MB RAM budget.

Rust/Slint was the initial candidate. Native Win32 was selected after inspecting the available toolchain and prioritizing minimal dependencies, direct memory control, and familiar Windows accessibility/keyboard behavior. This implementation targets Windows; a future macOS/Linux UI would require a separate presentation/platform layer.

## Dependencies

```text
main.cpp: composition and application lifetime
    |
    +-- presentation/MainWindow --> application/TaskService --> TaskRepository
    |     (never shown)                                     ^
    |           |                                           |
    |           +-- NotchWindow: the whole interface        |
    |           |       +-- tool panels and TaskEditor      |
    |           +-------------- read queries ---------------|
    |                                                       |
    +-- infrastructure/SqliteRepository ---------------- implements
                            |
                     system winsqlite3.dll

domain/Task, Query, Counts, validation: independent of the UI and database
platform/windows_util.h: text conversion and Windows path helpers
```

Perch normally runs in one process. Manual Windows clock sync can briefly start a second copy for administrator approval. While the dock hides the taskbar, a second copy started with `--taskbar-guard` waits for the first and puts the taskbar back if it stops. Search uses a short-lived debounce timer. Pending reminders arm one timer for the next reminder, capped at 60 seconds to accommodate clock changes and resume. No reminder timer runs when none are pending. Only one due task is read and displayed at a time. The native dialog uses a reentrancy guard, records delivery after dismissal, and leaves completion and undo history unchanged. Errors remain visible and retry after a minute.

## Layers

- `domain/`: task values and title validation. No Windows UI or SQL.
- `application/`: repository interface and task use cases. A bounded, one-step undo record captures the previous task only after successful writes.
- `infrastructure/`: SQLite C ABI loader, RAII statements, schema migrations, parameterized queries, ordered pages, aggregate counts, and transactional initialization.
- `presentation/`: the notch, its tools, the settings, the task editor, reminder cards and themed messages, built from native controls. `theme.h` shares palette tokens and drawing primitives; `message_dialog.cpp` presents confirmations as a sheet below the notch. It uses application services for writes and the repository interface for reads.
- `platform/` and `main.cpp`: local data location, settings, tray icon, startup entry, portable mode and an instance guard per data path.

## Data model and persistence

Schema version 4 stores tasks in `tasks(id, title, completed, starred, created_at, updated_at, due_at, reminder_minutes, reminder_delivered_at, snooze_until, repeat_rule)` and daily focus totals in `focus_days`. A zero `due_at` means no time and `reminder_minutes=-1` means no reminder. Timestamps are UTC Unix seconds. Versions 1 to 3, including Tandone databases, upgrade in one transaction after the file is copied to `<database>.v<N>-backup`.

Reminder queries ignore the visible list and page. A reminder is acknowledged only when its card is answered, so unanswered ones return after a restart. Changing a task's time rearms it; Undo of an unrelated change does not replay it. `platform/task_time.h` owns local time conversion and repeat dates. Monthly repeats keep their original day and use the last day of shorter months.

Parameterized statements protect literal text. Unicode uses SQLite's UTF-16 interface. Changes are appended to SQLite's write-ahead log, so a save does not wait for the disk and survives a crash of the app. The `Upkeep` thread flushes the log about 150 ms after a change, which is the most a power failure can lose, and folds a long log into the database. Network folders use a rollback journal with FULL synchronous mode instead. All statements are finalized by RAII and database/library handles are closed on shutdown. Newer unsupported schema versions are rejected rather than overwritten.

The same thread writes a checked copy to `backups\tasks-YYYY-MM-DD.db` once a day and keeps the newest seven. Before opening the database, `main.cpp` runs a quick check. If the file is damaged, it offers to restore the newest readable copy; the damaged file is renamed and never deleted.

Future schema changes must add explicit, transactional `user_version` migrations. Never replace an existing database during an upgrade. Migration tests should start from a previous schema and verify its data is retained.

## Power scheduling

`application/power_schedule.h` implements a session-only, one-shot scheduler using an injected `PowerGateway`. `presentation/power_window.cpp` provides the native date/time controls and a timer only while an action is pending. It reuses UTC/local conversion from `platform/task_time.h`, the shared palette, accessible native controls, and DPI scaling. No database migration or background worker is needed.

`platform/power_control.cpp` checks and temporarily enables `SE_SHUTDOWN_NAME`, restores the previous privilege state, and reserves one scheduler per Windows session with a named mutex. The final 60 seconds use an in-app monotonic countdown, preserving elapsed-time behavior across wall-clock changes without submitting anything to Windows early. At execution, `InitiateSystemShutdownExW` receives a null message, zero timeout, and forced application closing enabled, suppressing the Windows warning and closing applications with unsaved work. Pending times missed before the final countdown are discarded; sleeping during that countdown cancels it. Cancellation and app exit only clear local state and release the reservation; no OS abort call is needed or possible after immediate execution. On success the scheduler releases ownership and reports that Windows received the request. Initiation failure disarms the schedule without retry. Fake-gateway tests exercise silent waiting, exact deadlines, cancellation, one-shot delivery, missed times, clock changes, and permission failures without powering down the test computer.

## Keeping memory bounded

- SQL reads are capped at 256 rows by the repository interface. The notch asks for one page at a time, so memory does not grow with the number of tasks.
- Rows are read before the view changes. Painting performs no database I/O.
- A tool panel is created the first time it opens and kept, so its state survives while the notch is closed.
- The SQLite page-cache target is 512 KiB. SQLite can use additional memory for statements and sorting; the process-level measurement is the actual acceptance criterion.
- Undo holds one task. Search and task input have fixed length limits. Fonts are recreated only on DPI changes and released after use.
- The app uses direct native painting, small generated geometric assets, and system fonts. Windows are painted through a temporary bitmap. Only the notch keeps its surface between frames, at most the size of the open shape.

Do not trim the working set to manufacture a low RAM reading. Record both private committed memory and total lifetime peak working set. Repeat memory verification after feature additions and dependency/toolchain changes.

## Adding features

For a new task property: extend the model, add a versioned migration and focused queries, add a service action with Undo, then its controls. Test storage and rules separately from drawing.

Keep reads synchronous only while their measured latency remains appropriate for the bounded local workload. If future queries or features become slow, use one bounded worker and marshal results to the UI thread; do not create a thread per task or introduce an unbounded event queue.

## Stopwatch

`domain/stopwatch.h` owns elapsed time, pause/resume, and bounded lap/split history. Callers supply monotonic milliseconds; calendar changes cannot affect timing. `presentation/stopwatch_window.cpp` resolves the Windows 64-bit uptime clock, including sleep, and owns a panel in the notch, keyboard handling, clipboard/CSV export, and lap statistics. Its display timer only repaints; elapsed time is calculated from clock samples, so delayed messages do not accumulate drift. Pausing stops display updates and excludes the paused interval. Laps are capped at 1,000 and exposed to Windows in pages of 128. Closing the notch retains the session; exiting the app releases it. No database migration or task writes are involved.

## Automatic Windows clock correction

The main window owns one `GoogleClock` with Windows correction enabled and shares it with the local calendar. A lightweight timer starts a bounded network worker at startup and every five minutes, with immediate checks after resume, system-time changes, or Sync Google. Closing the notch does not stop this check. Failed network attempts retry after one minute. Default `GoogleClock` instances, including the live test probe, only read time.

After a successful network sample, `platform/google_time.cpp` compares the current Windows UTC time with the sample advanced by monotonic elapsed milliseconds. `correctComputerClock` ignores unsynchronized, failed, in-progress, stale (over ten seconds), and out-of-range samples. Automatic checks and Sync Google ignore NTP drift below two seconds and HTTPS drift below five seconds. The production setter converts UTC milliseconds to `SYSTEMTIME` and calls `SetSystemTime`, preserving the time zone. Automatic corrections over five minutes also need a Google HTTPS response that agrees within ten seconds, because NTP is unauthenticated. `WM_TIMECHANGE` handling rearms reminders.

Only **Set Windows clock** in the calendar requests `ClockSync::ForceWindows`. It skips the drift threshold and can request one-time elevation if the setter reports insufficient permission. The worker starts the same executable with `runas` and a fixed `--sync-windows-clock` argument. That path fetches fresh time after approval, applies it once, and exits before the UI or task database opens. It accepts no timestamp and cannot request elevation again. The original worker checks the Windows clock against the advancing Perch sample before reporting success. Tests inject both the setter and permission request.

## Prayer times

The notch, the prayer panel and prayer reminders share the main clock's one-second timer. The selected city determines the local Gregorian day independently of the task calendar and Windows display time zone. The window caches three solar days and compares UTC instants, including an Isha that crosses midnight and the following Fajr. It recalculates at the city's date change or when preferences change. `application/prayer_reminder.h` selects undelivered prayers within the chosen lead window and skips prayers already started. The lead setting and per-prayer delivery watermarks persist in prayer.ini. There is no additional worker or background service.

The weekly Surat Al-Kahf card uses the same timer and city day. It is due on Friday from 09:00 until Maghrib and stays due until answered with Done, including across a restart. `KahfReminder` and the last answered day, `KahfDelivered`, persist in prayer.ini.

`platform/adhan_audio.h` plays `adhan.mp3` from the data folder when it exists, otherwise the embedded recording, through Windows MCI. **Adhan** in the prayer times offers Off, at prayer time, or 5, 10, 15 or 30 minutes before. A failed playback keeps the card. The embedded recording is the Adhan of the Grand Mosque in Makkah, recited by Sheikh Ali Ahmed Mulla (2:38, 16 kbps mono). No licence was found for it: it is included without one, by the owner's decision of 30 December 2026.

The domain uses the [solar equations and conventions documented by PrayTimes](https://praytimes.org/docs/calculation), with a one-minute Dhuhr margin, sunset for Maghrib, rounding to the nearest minute and angle-based twilight limits. Umm al-Qura uses the existing Hijri calendar to select a 90- or 120-minute Isha interval at sunset. When the necessary solar events are absent, the UI reports the schedule as unavailable.

The city picker scans an embedded [GeoNames](https://www.geonames.org/export/) extract in place, with [Unicode CLDR time zone mappings](https://unicode.org/cldr/charts/latest/supplemental/zone_tzid.html). The generator in tools/generate-prayer-cities.py documents the source files. Regeneration is independent of the offline build. The platform layer uses Windows dynamic time zone rules for each UTC instant and stores the GeoNames ID and calculation preferences in prayer.ini in the active data folder. No database migration is needed.

## Notch and reminder cards

`application/notch_presenter.h` turns a snapshot of the app into the one activity to show. `application/focus_timer.h` owns intervals on a monotonic clock. `domain/quick_capture.h` parses capture text. All three are free of windows and covered by `tests/feature_tests.cpp`.

`presentation/notch_window.cpp` draws the shape in a layered window and places native controls in a second window above it. `MainWindow` is a hidden top-level window. It implements the `NotchHost` interface and owns the `TaskService`, the one Undo, every timer and the tray icon, so they outlive any open view. `presentation/card_stack.cpp` shows reminders without activating them.

`MainWindow::notchFeatures` is the one list of what the app can do. The notch draws its tiles and answers its search from that list, and `notchRun` carries out a choice. To make a new feature reachable, add one entry with its category; `tile` also gives it a place among that category's tiles and tabs. `application/notch_features.h` holds the matching rules.

`presentation/motion.h` is the single animation clock. A small thread waits for the display's refresh and posts at most one frame at a time to the window thread, which does all the drawing. A late frame pauses the clock, so motion is never skipped. The thread sleeps when nothing moves.

Tools are child windows of the notch, created by `createTool` in `tool_panel.h`. A tool's `show` returns the control that should have the keyboard; `NotchWindow::showTool` places it under the header, always 96 high, and shows it. The header shows the tool's category and the other tools in it. A tool that needs its own tabs or buttons there, as the task editor does, answers `toolHeaderMessage`. `sayInNotch` shows a short message over the tabs. `closeTool` asks the notch to return to the previous view. To add a tool, follow that pattern and add an entry to `notchFeatures`.

`task_editor.cpp` edits a `TaskDraft` and knows nothing about storage. `MainWindow::editorAction` saves it as one change, so one Undo restores every field. A draft with unsaved changes stays in the hidden panel and is reopened by `notchResume`.

`platform/media_session.cpp` reads the media controls Windows shares between apps. One worker starts with the first request and answers once a second while the closed or open notch can show it. `application/media_clock.h` counts the time between an app's reports and is covered by `tests/feature_tests.cpp`. Titles are only drawn, never stored.

While the pointer is on the closed notch, a 40 ms timer checks it and Ctrl. Pressing Ctrl fades both notch windows and gives them `WS_EX_TRANSPARENT`, so clicks reach the app underneath until the pointer leaves. The timer stops then. `SeeThrough` in `notch_presenter.h` holds the rule. Once a second `stayAbove` walks the windows above the notch and raises it again when one covers it, except over a game that owns the display. `coversNotch` in `notch_presenter.h` holds the rule: menus, tooltips, the taskbar, cloaked, click-through and Perch's own windows are left alone. `followScreen` then moves the closed notch to the monitor of the foreground window, unless **Notch follows your screen** is off.

Files dropped on the notch arrive through an OLE `IDropTarget` registered on both notch windows; `WinMain` calls `OleInitialize`, and without it the notch simply accepts no drops. `MainWindow::notchShelve` adds them to `ShelfWindow`, whose `FileShelf` (`src/domain/file_shelf.h`) keeps paths only, newest first, at most 40, in `shelf.txt` written through a temporary file. Dragging out uses the shell's own data object and `SHDoDragDrop`. The media row sends `MediaCommand` values to `MediaSession`, whose worker calls the Windows media controls and reports which of Previous and Next the app offers. While the notch is turned off, `MainWindow` uses a card for a finished focus session and for the last minute before a scheduled shutdown.

Menus, confirmations and file pickers opened from the notch count as part of the visit. Any other window coming to the front collapses it, unless the open tool is pinned.

`exitPerchCommand` ends the process.

## Extras

`presentation/extras.cpp` holds the tools added beside the core: tasbih and prayer log, timers, water and keeping awake, system readings, sound, brightness and radios, clipboard history, download notices, capture, weather, lyrics, the dock and Perch's bird. Each is a `Companion` (`companion.h`) made in `extras.cpp`. It adds entries to the notch's feature list, may put a `NotchExtra` in the snapshot (quiet, running or urgent, which decides its place in `presentNotch`), and keeps its settings in the `[Extras]` section of `settings.ini`. `MainWindow` reaches them only through `Extras`; the bird goes last because it reacts to the others. New tools derive from `ui::Board`, which gives them the notch's parts, colors, pages and keys.

Every screen is built from the same parts. `presentation/compact_layout.h` holds the sizes as plain arithmetic: the frame for a screen, equal columns, tab rows and pages. `presentation/compact_parts.h` holds the parts: tabs, tiles, setting cards, switches, buttons, fields, progress rings and page tracks. Each part is a native control with only its painting replaced, so keep it that way for keyboard and screen reader use. `presentation/panel.h` is a tool's window, with its colors, scale, messages and Escape. `presentation/board.h` builds on it for a tool with pages: `make` creates the parts, `rows` says how many there are, and `compose` places the ones in view on a row of 720 × 96. The settings screens are lists of `SettingItem` given to one `SettingsWindow`. `tests/compact_parts_tests.cpp` builds screens from the parts alone; run it with a folder to save their pictures.

Anything that changes Windows or uses the network sits behind an interface with a stand-in: audio, brightness and radios, the clipboard, the window list and taskbar, text recognition and `webGet`. `AppOptions::controlSystem` and `AppOptions::network` choose the real ones in `main.cpp`; tests leave them off, so they never change the computer they run on or reach the internet.

Slow calls run on one worker per tool and post their results to a message window. Weather and lyrics load WinHTTP only when they are on, send nothing until then, and cache what they found: one forecast, and lyrics for at most 50 songs. Clipboard history holds at most 30 texts and is never written to disk.

The dock is a layered window drawn with GDI+, with icons for at most 16 programs and DWM thumbnails while previews are open. Hiding the taskbar sets it to auto-hide and hides its windows. The previous setting is kept in `TaskbarRestore` until it is put back, so a guard that could not help is covered by the next start.

## Release packaging

The executable links its C++ runtime statically and loads SQLite by its full Windows system path. `DEPENDENTLOADFLAG` limits other imports to System32. `tools/verify-hardening.ps1` fails the build if ASLR, DEP, Control Flow Guard or that flag is missing.

Both ZIPs use an explicit file list, so a data folder can never be packaged. The portable one adds an empty `perch.portable`. Builds are unsigned.

`installer/Perch.iss` lists its files the same way and installs for the current user in `%LOCALAPPDATA%\Programs\Perch`. Its `AppId` ties updates to the installed copy and must never change. An update closes that copy through the Windows Restart Manager, which `WM_ENDSESSION` already handles, and reopens it. Uninstalling waits until Perch is closed, removes the startup entry only if it points to that copy, and never touches the data folder.
