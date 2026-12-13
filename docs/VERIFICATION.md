# Verification results

## Adhan reminders — 12 December 2026

The build passed the prayer suite, 107 core checks, 111 Calendar checks, 48 clock checks, 34 power checks, and the existing civil calendar suite. New prayer checks cover all five lead-time boundaries, disabled reminders, late ticks, expired prayers, midnight-crossing Isha, tomorrow's Fajr, clock rollback suppression, and persisted lead/delivery settings. Existing city preferences default to the requested 15-minute lead.

A disposable portable instance displayed the new reminder selector at 15 minutes, the Arabic label and the preview button. Its Fajr delivery watermark was saved during the lead window. A separate smoke executable using the production audio adapter successfully opened the embedded MP3, started playback and stopped it through Windows MCI outside the sandbox. The sandbox itself denied MCI initialization. Full-length listening, physical speaker output and every minimize/resume environment were not separately verified.

A 12.98-second sample of that small native session recorded a **29,544,448-byte lifetime peak working set**, **20,353,024-byte peak private committed memory**, and 0.016 CPU seconds, below the 50,000,000-byte ceiling. This does not repeat the large-task benchmark. The report is retained in ignored build/adhan-memory.json.

The existing dist/Perch executable was running and could not be overwritten. Separate updated regular and portable archives were created as dist/Perch-Adhan-Windows.zip and dist/Perch-Adhan-Portable-Windows.zip. Their explicit file lists exclude task data; both embedded executables match the tested build, SHA-256 `8F8F2844CC253C2D8E3A055B68C5D40F63FAC15418A656CB0E171CFBE4D37CCE`. The isolated review app was closed; the user's original app was left running.

## Prayer times — 12 December 2026

The regular and portable releases contain the tested executable with SHA-256 `C668BD302A541D6940C7E6C053A032169126C83574D31A60C9D50A8EC124AAA7`. Both archives passed file and content checks. The portable smoke test passed startup, relocation, task persistence, marker compatibility and database integrity. All existing calendar, clock, core and power suites passed alongside the new prayer tests.

The prayer tests cover the five boundaries, tomorrow's Fajr, an Isha past midnight, standard and Hanafi Asr, the start of Ramadan, polar day, summer twilight, the date line, daylight saving, fractional UTC offsets, location search and preference persistence. All five displayed times in Cairo on 12 December matched the [Egyptian-method timetable published by Online Hijri](https://onlinehijri.com/en/prayer-times/cairo/monthly) to the minute.

A separate check exercised all 34,274 entries across 127 Windows zones on four dates in 2026. Of 137,096 city and date pairs, 84 high-latitude cases returned unavailable. All other schedules had ordered prayer times and a local solar noon on the requested date. This checks consistency across the data set. Local timetables can still vary.

Native checks at 125% scaling used disposable data folders. They covered first use, empty results, Cairo selection, canceling a change, switching to Obour, restoring it on launch, forgetting the location, and switching to New York after Isha. The New York view showed the previous local date relative to Cairo and the next day's Fajr. The compact sidebar and resized prayer window were checked for clipping.

With 10,001 synthetic tasks, page and filter changes and a city change, the three-minute run peaked at **19,017,728 bytes** of working set. A 57.52-second sample during that run recorded 6,172,672 bytes of peak private committed memory. The visible countdown advanced twice across minute boundaries. The prayer window was hidden for the last part of the run. An earlier run recorded a 27,897,856-byte lifetime peak, but the Windows clock changed during that run, so the repeat used a monotonic stopwatch. Both peaks were below 50,000,000 bytes.

## Force sync Windows — 12 December 2026

The regular and portable executables match the tested build with SHA-256 `3C50B29C0CAACA386A5F33E28DBB72821DA4749D6002C8E13B724931261217AD`. All 48 clock, 107 core, 111 Calendar and 34 power checks passed, along with the date suite and portable startup and relocation check. The new clock tests use a simulated setter and approval callback to cover small and zero drift, cancellation, permission failures, and stale or unavailable time.

Native accessibility inspection in an isolated portable copy confirmed **Force sync Windows** at the top of Calendar, a live Google NTP connection and a clock difference requiring permission. The test did not approve elevation or change the Windows clock. The successful elevated write and the resulting Windows taskbar display still need live confirmation.

## Automatic Windows date and time correction — 12 December 2026

The main app now checks Google time at startup, every five minutes while running (including minimized with Calendar closed), and after resume or Windows-time changes. It shares the same clock with Calendar and corrects the Windows UTC date/time after successful fresh samples when drift reaches two seconds for NTP or five seconds for HTTPS. The existing time zone stays in place. Permission errors are reported in Calendar; Run as administrator is needed on accounts without system-time privilege.

The release build passed **38 Google/Windows clock checks**, **107 core checks**, **111 Calendar checks**, **34 power-scheduler checks**, and the calendar suite covering **375,835 Gregorian dates, 64,850 Umm al-Qura dates, and 4,392 .NET reference boundaries**. Clock tests inject a fake setter and cover ahead/behind dates and years, both drift thresholds and directions, matching time without a write, stale/failed/in-progress/fallback samples, invalid targets, permission failures, and unexpected Windows errors. They do not change the machine's clock. A separate read-only `clock_tests.exe --live` probe outside the network-restricted sandbox successfully synchronized using Google NTP.

Native accessibility inspection of an isolated portable instance confirmed the Google NTP source and the actual **Windows clock differs / Run Perch as administrator** status: the app did not claim successful correction when Windows denied permission. This also exercised the production correction adapter without changing the machine's time. Pixel-level validation remains unconfirmed because the screenshot helper returned an unrelated foreground window despite returning Perch's correct accessibility tree. No high-DPI or short-window visual validation is claimed.

A focused **5.64-second / 19-sample** memory check with the calendar open measured **17,854,464 bytes lifetime peak working set** and **3,620,864 bytes maximum private committed memory**, below the 50,000,000-byte ceiling. This small-workload check is recorded in `build/clock-correction-review/memory.json`; it does not replace the large-data reference workload.

Both regular and portable executable copies match the tested build: SHA-256 `86DFDC760DA7F26E897DFD1A7C36950D9923C5224101E001B85C44597201FB72`. Both release ZIPs were rebuilt after closing the previously running regular app. The portable smoke check passed current-binary and clean-file checks, startup, Unicode paths, an unrelated working directory, task/schedule persistence after relocation, the legacy marker, and database integrity. User task databases were not edited. Successful real Windows clock correction was not forced during verification; its decision and error paths were tested with the injected setter.

## Umm al-Qura and Google clock correction — 10 December 2026

The Hijri view now uses bundled `UmAlQuraCalendar` month lengths for 1318–1500 AH (1900-04-30 through 2077-11-16). Tests cover **64,850 supported Umm al-Qura dates**, **4,392 month-boundary references generated independently by .NET**, and **375,835 Gregorian task dates**. Out-of-range Hijri dates are explicitly unavailable; the former civil formula is not used as a fallback. The reference confirms 2026-12-10 = 1448-07-01.

The Google clock passed **17 deterministic checks** for packet correlation, server synchronization/stratum, timestamp validity, processing/network delay, era rollover, elapsed-time anchoring, signed UTC offsets and local-date rollover. **107 core, 111 Calendar, and 34 fake-OS power checks** also passed. No real shutdown/restart was triggered.

The live `build/clock_tests.exe --live` check succeeded through **Google Public NTP**, displaying Cairo's UTC+02:00 offset. An independent Python NTP query and Google's HTTPS Date header agreed within one second, and differed substantially from the computer's clock. This confirms why an OS-only clock/date was insufficient here. The app now derives the live clock, today's two dates and Now selection from one Google-based timestamp, advances it with an elapsed-time clock, and clearly distinguishes lower-precision Google HTTPS or computer-time fallback. Network access in the live probes required execution outside the network-restricted development sandbox. No task content or credentials were sent.

Native screenshot validation of this correction remains unavailable: the desktop helper reported a minimized test window, then detected concurrent user input when restoring it. No further desktop input was attempted. Earlier captures do not certify the new source-status text or the scrolling correction. Test folders remain isolated under ignored `build/`. Calendar Google synchronization does not change Windows time or the existing Windows-based task-reminder scheduler.

## Built-in Gregorian / Islamic civil calendar — 10 December 2026

The release compiler built the offline calendar and both regular/portable packages. **375,835 paired dates (1971–2999)** passed Gregorian/Hijri round-trip and valid-date checks, alongside civil epoch/new-year anchors, leap-cycle checks, strict ISO input validation, **107 core checks, 111 Calendar checks, and 34 power-scheduler checks**. Core checks cover second precision in local/UTC conversion, fixed Gregorian/24-hour display, and persistence after reopening SQLite. The power UI explicitly retains minute-level scheduling.

Native inspection in isolated portable folders confirmed the live clock, parallel month grids, corresponding Gregorian/Hijri day selection, corrected accessible Gregorian field label, and transfer into the task composer. A task saved through the UI retained **19:58:15** in both its row and SQLite. Synthetic data stays under ignored `build/calendar-review/` and `build/calendar-smoke/`.

The finish review identified short/scaled-window overlap. The final source uses a native vertical scrollbar below 654 logical client pixels, scrolls all content and actions together, and brings keyboard-focused controls into view. The default-size captures are in `build/calendar-review/*-windows.png`; the scrolling correction and high DPI/high contrast still need live visual verification. Further desktop input was stopped when the capture helper returned an unrelated foreground browser instead of the test app. No claim is made for that invalid capture or for the interrupted keyboard-only test.

A focused **5.24-second / 19-sample** check before the scrolling correction measured **16,691,200 bytes lifetime peak working set**. This is a small-workload feature check, not the large-data reference workload or a measurement of the final scrolling build. The report is `build/calendar-review/memory.json`.

Final regular and portable executables match `build/Perch.exe`, SHA-256 `E6EE970E235387EC94FC90E5039E0426B972FF017CEDFE2766F00D8109F66904`. No live Google mutation or real power action was performed for this change.

## Power schedule — 6 December 2026

The forced, silent power-action release build passed **105 core checks, 111 Calendar checks, and 34 power-scheduler checks**. The power checks use an injected fake OS gateway: past/current-time rejection, one pending schedule, Shutdown/Restart selection, silent final-minute waiting, no early OS submission, exact-deadline execution, one-shot submission, cancellation before execution, permission/start failures, missed deadlines, far-future dates, system-clock changes, and uptime-counter wrap. The Windows adapter now submits a null message, zero timeout, and forced application closing at execution. No real shutdown, restart, or Windows shutdown countdown was initiated during testing; the forced OS action remains unverified live.

Native UI inspection in an isolated portable data folder confirmed the sidebar entry, action-specific button captions, date/time fields, a one-hour-future restart schedule, disabled armed form, exact target-time status, and cancellation back to idle before OS submission. A review correction shortens the visible sidebar label to **Power** at compact widths while preserving the accessible name **Power schedule**; the compact capture was reviewed and the fix passed. Captures are under `.impeccable/review/power-*.jpg`. Real timed OS execution/cancellation, sleep/resume, high DPI, and high contrast remain unverified live.

A final **8.26-second / 31-sample** small-workload check measured **16,830,464 bytes lifetime peak working set**, below 50,000,000 bytes. An earlier scheduler-interaction preview peaked at 17,305,600 bytes. These are focused feature checks, not a repeat of the large-task reference workload. Reports remain under ignored `build/power-final-memory.json` and `build/power-memory.json`.

Both regular and portable packages were refreshed. Their executables match `build/Perch.exe`, SHA-256 `649D70BDB3BA4D2C898D86144FB84051B75138D1F82F3B204747F8A83AF5F538`. The portable smoke check passed clean release contents, executable-relative storage, Unicode paths, unrelated working directory, task/schedule persistence after relocation, legacy marker compatibility, and database integrity. Power schedules themselves are session-only; the smoke check's persisted schedules refer to task dates/reminders.

Verified on 5 December 2026, Africa/Cairo, on Windows 10 22H2 (build 19045), with a release x86 build produced by MinGW GCC 6.3.0.

## Google Calendar integration

The Calendar implementation builds with the release compiler. **105 core checks and 111 Calendar checks passed (216 total)**, covering real Windows SQLite migration/rollback, bounded seeding, coalesced same-second edits, stale responses, event-generation replacement after delete/Undo, restart/backoff, connection-wide cooldown, account isolation, event payloads/Unicode, PKCE, callback/client-file validation, fake HTTP conflicts/errors, real worker/message completion, sign-in cancellation, shutdown and deleted-task cleanup error visibility. The release build log is under `build/calendar-build.log`. Final portable checks passed with schema version 3, notices, clean packaging, relocation, Unicode paths and data integrity.

Observed the Calendar sidebar entry, native settings, accessible control names, disabled pre-connection actions, and opening/cancelling the Desktop client file picker in an isolated test app. File import parsing is covered by deterministic tests. Subsequent live validation on 5 December 2026 loaded a Desktop OAuth client, completed interactive consent, and enabled publishing. A sample task created through the normal Perch UI showed **Calendar: Synced** and appeared in the Google Calendar web UI under **Perch**, with the expected title, 15-minute duration, five-minute notification, private visibility, and free availability. The task's 23:55 Cairo start matched Google's 22:55 CET display. Actual timed device notification delivery, live edit/completion/Undo recovery, high DPI, high contrast and exhaustive assistive-technology behavior remain additional checks.

A development-only 10,000-task fixture exercised the real UI, durable queue, worker, retry persistence and Windows HTTPS transport. A public unauthenticated UserInfo probe returned the expected HTTP 401; **no task content, account token, or event mutation was sent**. The initial scan reached all 10,000 rows. Over **180.35 seconds / 680 samples**, lifetime peak working set was **24,612,864 bytes**, max sampled working set **24,272,896 bytes**, and max private committed memory **9,224,192 bytes**, below 50,000,000 bytes. No working-set trimming was used. See `build/calendar-memory-report.json`; fixture executable SHA-256: `B7BABA5B72A38444BEFDA64FF43AB3B3C6D30ECD85DB099F9FD0E722057D8180`.

This fixture was a checkpoint before the final connection-wide cooldown, and is not the release executable or a live Google event workflow. The final cooldown prevents one transient failure from probing every queued task. The retained fixture source limits the public TLS probe to one request per run. Build it with `tools/build-calendar-memory-fixture.ps1` in a fresh fixture data folder; the script refuses to overwrite an existing fixture database. UI screenshot capture for the large fixture timed out, so no interactive large-list claim is made for this pass. The memory result supports the exercised components; live authorized sync and the full interactive reference workload remain separate checks.

## Theme consistency

The shared theme was checked in an isolated portable database with empty and populated task views, selected/editing states, reminder choices, context menus, About, reminder delivery and dismissal, and the stopwatch window. The navy/ivory/coral/mint identity now comes from `presentation/theme.h`; native messages and confirmations share `presentation/message_dialog.cpp`. Date/time editing and the calendar popup retain Windows rendering. Test data remains under ignored `build/`.

At the task/stopwatch checkpoint, **1,104 core checks passed** and release packaging succeeded. The final theme presentation units (`window.cpp`, `message_dialog.cpp`, and `stopwatch_window.cpp`) compile independently with the release compiler and warning flags. A later full-build attempt encountered Windows SDK compatibility errors in the Calendar integration being developed concurrently; this theme pass does not certify that integration or its release packages. Compact-window resizing, high DPI, high contrast, and exhaustive assistive-technology behavior were not independently verified during this pass.

## Stopwatch addition

The stopwatch build passed all existing task/SQLite checks plus deterministic timing checks covering idle behavior, repeated start/pause, pause exclusion, resume, lap versus cumulative split durations, current-lap timing, multi-day elapsed time, centisecond formatting, hours above 99, reset, and the 1,000-lap capacity while elapsed timing continues. The native window, sidebar entry, live timing, keyboard lap recording, lap/split rows, statistics, and accessible control names were observed in an isolated portable session. The test window was receiving user input during inspection; the remaining controls were reviewed in source without interrupting that session. Sleep/resume, high DPI, high contrast, export-dialog interaction, and exhaustive keyboard flows were not separately exercised.

A 12.22-second stopwatch-session memory sample measured **17,211,392 bytes lifetime peak working set**, under 50,000,000 bytes, and 0.109 CPU seconds. This is a small stopwatch workload, not a repeat of the 10,001-task benchmark below. The JSON report is retained under ignored `build/stopwatch-memory.json`. Both release executables match the tested build (SHA-256 `3096B1D99E5181FE9F863E098B89524CA537C27809B496DC5D7786EDB62440C3`). The regular and portable ZIPs were refreshed without including task data. The older results below describe their respective earlier builds.

## Core behavior

**88 checks passed** against the real Windows SQLite component. Coverage includes title trimming/limits, Unicode whitespace, blank/control-character rejection, stable IDs, completion, important filtering, bounded pages, literal wildcard/SQL-like search, Arabic/emoji persistence, markup as plain text, aggregate counts, missing-task errors, undo of additions/edits/completion/deletion, failed-operation undo preservation, and closing/reopening a database without data loss. Scheduling checks cover optional date/time, every reminder offset, exact due boundaries, invalid edits, bounded independent reminder queries, completed/deleted task suppression, delivery acknowledgement and stale acknowledgement protection, schedule edits/clearing with undo, restart persistence and missed reminders. A real version 1 fixture preserves its IDs, flags, timestamps, and titles on migration to version 2; reopening is idempotent and newer unsupported versions are rejected. Local date conversion round-trips a 2045 task on the x86 build.

## Task time and reminder UI checks

In an isolated portable test app, verified native date/time/reminder controls, saved a scheduled task with a one-day reminder lead, observed the native reminder dialog, and dismissed it without completing the task. The saved database contains the task time, offset, and delivery timestamp; `integrity_check` returned `ok`. Reopening retained delivery state and did not repeat the reminder. The final normal-window screenshot confirms the corrected HH:mm time field and populated task date/reminder details. The older MinGW headers misdefine the Unicode format message, so the implementation uses the supported ANSI message for the ASCII HH:mm format.

The user stopped desktop control before the remaining checks. Minimum-window resizing, full editing through the final UI, a minimized reminder, sleep/resume, and the updated large-data memory workload were not fully verified. The original memory measurements below apply to the earlier executable only, not this scheduling build. All synthetic tasks remain under ignored `build/`; no database is packaged.

The independent finish review returned **ship within the normal-window screenshot and code scope**, with no material findings. It did not independently rerun the tests or certify the remaining environments. The packaged executable matches the build that passed all 88 checks (SHA-256 `5D7E3A8E3BF8FC6949F29F33CAA24327157185B77EC8349ED4431A324B13622B`).

## Native UI

Verified through the running app: capture with Enter, selection, Ctrl+S important toggling, F2 inline editing, Arabic/emoji task editing, completion with Space, deletion, and Ctrl+Z restoration. The OS accessibility tree exposes the native inputs/buttons, task titles, and completed/important state.

With 10,001 tasks, verified that the bounded native list exposes working Previous/Next controls and advances from page 1 to page 2 to page 3, including Ctrl+Right navigation. Normal and maximized layouts were visually inspected. Empty and populated states were inspected. Static label backgrounds were corrected and rechecked.

Search/filter correctness is covered by the repository checks. Exhaustive screen-reader testing, minimum-window layout verification, Windows 11, alternate toolchains, multiple monitors, high DPI, and high-contrast mode remain additional environment checks; their implementation is not a claim of completed verification.

## Memory

Acceptance: **total process working set at or below 50,000,000 bytes**, including the operating system's lifetime peak. No working-set trimming was used. The app creates no helper processes.

The previously measured executable SHA-256 (before scheduling was added):

```text
0DBC4136F5D60984386647DABB0841FDB105AD7F693C21CFA13A8D5E256C7D37
```

Dataset: **10,001 tasks**, including 10,000 marked synthetic benchmark tasks, varied completion/important flags, Arabic/emoji, and literal wildcard characters. Input data and measurement output remain under ignored `build/`; the release ZIP contains no database.

| Measurement | Result |
| --- | ---: |
| Duration | 180.17 seconds |
| Samples | 685 |
| Initial working set | 16,576,512 bytes |
| Maximum sampled working set | 18,870,272 bytes |
| OS lifetime peak during measured session | 18,935,808 bytes |
| Maximum sampled private committed memory | 5,476,352 bytes |
| Final observed lifetime peak after additional UI/maximize checks | **19,574,784 bytes (19.57 MB)** |
| Limit | 50,000,000 bytes |
| Result | **PASS on this workload and environment** |

The 180-second session included native accessibility inspection and task-page navigation. Additional UI/maximize checks followed the timed session; the final lifetime peak above includes them. A separate five-second idle observation recorded zero additional CPU seconds. The stress session's CPU use includes automated accessibility inspection and is not an idle CPU measurement.

An earlier implementation exposed all 10,001 rows to the native owner-data list. Accessibility enumeration pushed its lifetime peak to 56,492,032 bytes. That failed design was replaced with a 128-row native page, bounded eager reads, and no database queries during paint/accessibility callbacks. The table reports the corrected build.

This is measured evidence, not a guarantee for every Windows version, display scale, workload, or future feature. Repeat the supplied process-level measurement after adding features or changing the toolchain. The test is three minutes, not a long-duration soak test.

## Data and packaging

The earlier benchmark database's `PRAGMA integrity_check` returned `ok`; its schema version remained 1 and it retained 10,001 tasks. The original HTML prototype remains unchanged. The scheduling release packages the compiled executable that passed the 88 core checks, without a database; the previous executable's memory measurements must not be attributed to it.

## USB portable release

Verified on 5 December 2026 with `.\build.ps1 -Test -Package` and `python tools/verify-portable.py`. All 88 core checks passed. The portable ZIP contains exactly `Daylight.exe`, `README.txt`, and the empty `daylight.portable` marker; its executable matches the freshly compiled build. The regular ZIP still contains only the executable and README. Neither archive includes a database.

The packaged executable started from a folder containing spaces and Arabic characters, with an unrelated working directory. It created an empty schema-version-2 database in its own `data/` folder and shut down normally. After inserting a synthetic Unicode task with an important flag, task time, and reminder offset, the entire folder was copied to another location and the original removed. Relaunching retained every task field, and `PRAGMA integrity_check` returned `ok`. No files were created in the unrelated working directory. The disposable test folders were removed after verification.

Relocation was checked between folders on this computer. Physical USB media, drive-letter changes, and another Windows computer were not available for this check. The existing runtime resolves portable data relative to its executable, without a stored drive letter; this change only adds packaging and instructions and does not change application code.
