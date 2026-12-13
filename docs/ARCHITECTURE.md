# Desktop architecture

## Decision

Use a native C++/Win32 executable with Windows GDI/GDI+ rendering, system controls, and the Windows SQLite system component. The primary constraint is a measured 50 MB RAM budget. The existing HTML file has no persistent data format, reusable application layer, or build infrastructure to migrate.

Rust/Slint was the initial candidate. Native Win32 was selected after inspecting the available toolchain and prioritizing minimal dependencies, direct memory control, and familiar Windows accessibility/keyboard behavior. This implementation targets Windows; a future macOS/Linux UI would require a separate presentation/platform layer.

## Dependencies

```text
main.cpp: composition and application lifetime
    |
    +-- presentation/MainWindow --> application/TaskService --> TaskRepository
    |           |                                           ^
    |           +-------------- read queries ---------------|
    |                                                       |
    +-- infrastructure/SqliteRepository ---------------- implements
                            |
                     system winsqlite3.dll

domain/Task, Query, Counts, validation: independent of the UI and database
platform/windows_util.h: text conversion and Windows path helpers
```

Perch normally runs in one process. Manual Windows clock sync can briefly start a second copy for administrator approval. Optional Google sign-in temporarily opens a loopback callback listener and the system browser. Calendar publishing uses one lazy network worker. Search uses a short-lived debounce timer. Pending reminders arm one timer for the next reminder, capped at 60 seconds to accommodate clock changes and resume. No reminder timer runs when none are pending. Only one due task is read and displayed at a time. The native dialog uses a reentrancy guard, records delivery after dismissal, and leaves completion and undo history unchanged. Errors remain visible and retry after a minute.

## Layers

- `domain/`: task values and title validation. No Windows UI or SQL.
- `application/`: repository interface and task use cases. A bounded, one-step undo record captures the previous task only after successful writes.
- `infrastructure/`: SQLite C ABI loader, RAII statements, schema migrations, parameterized queries, ordered pages, aggregate counts, and transactional initialization.
- `presentation/`: native input fields, accessible buttons, owner-drawn task rows, focus, responsive layout, high-DPI fonts, and feedback. `theme.h` shares semantic palette tokens and drawing primitives across windows; `message_dialog.cpp` presents themed native messages and confirmations. It uses application services for writes and the repository interface for reads.
- `platform/` and `main.cpp`: platform boundaries, local data location, startup options, optional portable mode, and an instance guard per data path.

## Data model and persistence

Schema version 3 retains `tasks(id, title, completed, starred, created_at, updated_at, due_at, reminder_minutes, reminder_delivered_at)`. The version 1 upgrade adds scheduling columns and a partial expression index in a transaction without replacing existing rows. A zero `due_at` means no task time; `reminder_minutes=-1` means reminders off. IDs are persistent SQLite integer keys. Timestamps are UTC Unix seconds; native date/time conversion and formatting avoid 32-bit `time_t` truncation for future task dates. A composite index supports unfinished/important/newest-first ordering. Completed tasks follow unfinished tasks.

The reminder query ignores search, filters, and pagination, and returns only unfinished, scheduled, undelivered tasks. Regular updates retain delivery state when the schedule is unchanged (including undo snapshots captured before a notification); changing time or lead time rearms delivery. Conditional acknowledgement cannot dismiss a subsequently changed schedule. Deletion undo restores scheduling fields and delivery state. `platform/reminder.h` formats reminder content, the presentation layer displays it through the shared native message dialog, and `platform/task_time.h` owns UTC/local Windows time conversion. Skipped daylight-saving local times fail round-trip validation; repeated local times follow the Windows conversion API. Reminders are checked on resume and system-clock changes, and missed ones catch up after reopening.

Parameterized statements protect literal text. Unicode uses SQLite's UTF-16 interface. SQLite's rollback journal and FULL synchronous mode provide atomic writes. All statements are finalized by RAII and database/library handles are closed on shutdown. Newer unsupported schema versions are rejected rather than overwritten.

Future schema changes must add explicit, transactional `user_version` migrations. Never replace an existing database during an upgrade. Migration tests should start from a previous schema and verify its data is retained.

## Power scheduling

`application/power_schedule.h` implements a session-only, one-shot scheduler using an injected `PowerGateway`. `presentation/power_window.cpp` provides the native date/time controls and a timer only while an action is pending. It reuses UTC/local conversion from `platform/task_time.h`, the shared palette, accessible native controls, and DPI scaling. No database migration or background worker is needed.

`platform/power_control.cpp` checks and temporarily enables `SE_SHUTDOWN_NAME`, restores the previous privilege state, and reserves one scheduler per Windows session with a named mutex. The final 60 seconds use an in-app monotonic countdown, preserving elapsed-time behavior across wall-clock changes without submitting anything to Windows early. At execution, `InitiateSystemShutdownExW` receives a null message, zero timeout, and forced application closing enabled, suppressing the Windows warning and closing applications with unsaved work. Pending times missed before the final countdown are discarded; sleeping during that countdown cancels it. Cancellation and app exit only clear local state and release the reservation; no OS abort call is needed or possible after immediate execution. On success the scheduler releases ownership and reports that Windows received the request. Initiation failure disarms the schedule without retry. Fake-gateway tests exercise silent waiting, exact deadlines, cancellation, one-shot delivery, missed times, clock changes, and permission failures without powering down the test computer.

## Keeping memory bounded

- SQL reads are capped at 256 rows by the repository interface; the UI requests 128.
- The native list also contains at most 128 rows. This bounds allocations inside the OS accessibility provider, which exceeded the target when it enumerated a 10,001-row owner-data list during stress testing.
- All current-page rows are fetched before updating the control. Painting and accessibility callbacks do not perform database I/O.
- The SQLite page-cache target is 512 KiB. SQLite can use additional memory for statements and sorting; the process-level measurement is the actual acceptance criterion.
- Undo holds one task. Search and task input have fixed length limits. Fonts and the row-height image list are recreated only on DPI changes and released after use.
- The app uses direct native painting, small generated geometric assets, and system fonts. No full-window bitmap is retained by application code.

Do not trim the working set to manufacture a low RAM reading. Record both private committed memory and total lifetime peak working set. Repeat memory verification after feature additions and dependency/toolchain changes.

## Adding features

For a feature such as due dates: extend the task model, add a versioned migration, add focused repository queries, implement a service action with undo semantics, then add its native UI. Validate persistence and domain behavior independently of drawing, followed by the real UI flow and memory check.

Add OS reminders through a platform adapter, not through task-domain code. Calendar publishing uses a separate sync service with explicit conflict/offline semantics; networking stays outside local saves and UI callbacks. See [Google Calendar integration](GOOGLE_CALENDAR_INTEGRATION.md) and [setup](GOOGLE_CALENDAR_SETUP.md). SQLite migration 2 -> 3 adds three tables and transactional triggers for durable publishing intent; optional OAuth credentials are stored outside the database in Windows Credential Manager.

Keep reads synchronous only while their measured latency remains appropriate for the bounded local workload. If future queries or features become slow, use one bounded worker and marshal results to the UI thread; do not create a thread per task or introduce an unbounded event queue.

## Stopwatch

`domain/stopwatch.h` owns elapsed time, pause/resume, and bounded lap/split history. Callers supply monotonic milliseconds; calendar changes cannot affect timing. `presentation/stopwatch_window.cpp` resolves the Windows 64-bit uptime clock, including sleep, and owns a modeless native window, keyboard handling, clipboard/CSV export, and lap statistics. Its display timer only repaints; elapsed time is calculated from clock samples, so delayed messages do not accumulate drift. Pausing stops display updates and excludes the paused interval. Laps are capped at 1,000 and exposed to Windows in pages of 128. Hiding the window retains the session; exiting the app releases it. No database migration or task writes are involved.

## Automatic Windows clock correction

The main window owns one `GoogleClock` with Windows correction enabled and shares it with the local calendar. A lightweight timer starts a bounded network worker at startup and every five minutes, with immediate checks after resume, system-time changes, or Sync Google. Neither minimizing Perch nor closing Calendar stops this check. Failed network attempts retry after one minute. Default `GoogleClock` instances, including the live test probe, only read time.

After a successful network sample, `platform/google_time.cpp` compares the current Windows UTC time with the sample advanced by monotonic elapsed milliseconds. `correctComputerClock` ignores unsynchronized, failed, in-progress, stale (over ten seconds), and out-of-range samples. Automatic checks and Sync Google ignore NTP drift below two seconds and HTTPS drift below five seconds. The production setter converts UTC milliseconds to `SYSTEMTIME` and calls `SetSystemTime`, preserving the time zone. Existing `WM_TIMECHANGE` handling rearms reminders.

Only the Calendar button requests `ClockSync::ForceWindows`. It skips the drift threshold and can request one-time elevation if the setter reports insufficient permission. The worker starts the same executable with `runas` and a fixed `--sync-windows-clock` argument. That path fetches fresh time after approval, applies it once, and exits before the UI or task database opens. It accepts no timestamp and cannot request elevation again. The original worker checks the Windows clock against the advancing Perch sample before reporting success. Tests inject both the setter and permission request.

## Prayer times

The sidebar, prayer window and prayer reminders share the main clock's one-second timer. The selected city determines the local Gregorian day independently of the task calendar and Windows display time zone. The window caches three solar days and compares UTC instants, including an Isha that crosses midnight and the following Fajr. It recalculates at the city's date change or when preferences change. `application/prayer_reminder.h` selects undelivered prayers within the chosen lead window and skips prayers already started. A shared presentation guard prevents overlapping task/prayer reminders. The lead setting and per-prayer delivery watermarks persist in prayer.ini. There is no additional worker or background service.

`platform/adhan_audio.h` streams an embedded Sheikh Ali Al Mulla Adhan MP3 through Windows MCI. It extracts to a temporary file for playback and closes the decoder and deletes that file on dismissal or destruction. Playback does not change volume or mute. The dialog title uses أذان الشيخ علي الملا; the timetable provides an Off/5/10/15/30-minute lead selector and a preview button. Audio failures preserve the visual reminder. The recording's source is documented in `resources/THIRD_PARTY_NOTICES.txt`.

The domain uses the [solar equations and conventions documented by PrayTimes](https://praytimes.org/docs/calculation), with a one-minute Dhuhr margin, sunset for Maghrib, rounding to the nearest minute and angle-based twilight limits. Umm al-Qura uses the existing Hijri calendar to select a 90- or 120-minute Isha interval at sunset. When the necessary solar events are absent, the UI reports the schedule as unavailable.

The city picker scans an embedded [GeoNames](https://www.geonames.org/export/) extract in place, with [Unicode CLDR time zone mappings](https://unicode.org/cldr/charts/latest/supplemental/zone_tzid.html). The generator in tools/generate-prayer-cities.py documents the source files. Regeneration is independent of the offline build. The platform layer uses Windows dynamic time zone rules for each UTC instant and stores the GeoNames ID and calculation preferences in prayer.ini in the active data folder. No database migration is needed.

## Release packaging

The Windows executable statically links its C++ runtime and loads SQLite from an absolute Windows system path. It does not search the working directory for a database DLL. Windows updates maintain that component. The embedded city list requires no separate files or runtime download.

The normal Perch release ZIP contains the executable, README.txt, and THIRD_PARTY_NOTICES.txt. The USB portable ZIP adds an empty `perch.portable` marker, enabling the existing executable-relative `data/` location without installation or manual setup. The older `daylight.portable` marker is also accepted. Both archives use explicit file lists so existing databases are never distributed. Portable upgrades replace the executable while retaining the marker and data folder. Normal releases retain `%LOCALAPPDATA%\Daylight` and the `Local\Perch.Data.` mutex identity so a rebrand does not strand tasks or allow duplicate writers across old and new app versions. The current build is unsigned; code signing and a managed installer are separate distribution work.
