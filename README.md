# Perch

A lightweight, offline task manager for Windows. **A little less to do.** An ink-blue sidebar, warm ivory workspace, coral actions, and mint checkmarks give your tasks a fresh home.

## Run

Open `dist/Perch/Perch.exe`, or extract `dist/Perch-Windows.zip` and open `Perch.exe`. No browser, account, downloaded runtime, or administrator access is required. Windows 10 version 1607 or later, or Windows 11, is required. The included build is x86 and runs on x86/x64 Windows.

Tasks are saved automatically to `%LOCALAPPDATA%\Daylight\tasks.db`. The About & shortcuts button shows the exact data folder. Close Perch before copying `tasks.db` as a backup. Keep Windows updated: the app uses Windows' maintained SQLite component.

Perch is the new name for Daylight. The existing `Daylight` data folder stays in place so your saved tasks open automatically. Older USB folders using `daylight.portable` also remain supported; copy in `Perch.exe` and launch it with the existing marker and `data/` folder together. Close the older app first.

### Run from a USB flash drive

Extract **`dist/Perch-Portable-Windows.zip`** to a folder on your flash drive and open `Perch.exe`. Or copy the entire `dist/Perch-Portable` folder to the drive. No installation or manual setup is needed. This edition includes `perch.portable`, which makes the app save tasks in `data/tasks.db` beside the executable.

Keep `Perch.exe`, `perch.portable`, and the entire `data` folder together when moving between computers; changing the drive letter is fine. The drive must be writable. **Close Perch before copying the folder or safely ejecting the drive.** Reminders work while the app is running on the current computer.

To bring existing tasks with you, close Perch, create the portable folder's `data` subfolder, and copy your existing `%LOCALAPPDATA%\Daylight\tasks.db` into it before first launch. Do not overwrite a portable database containing tasks you want to keep. To update the portable app, replace `Perch.exe` while it is closed and keep `data/` and `perch.portable`.

The normal `Perch-Windows.zip` continues to use LocalAppData. You can also enable portable storage manually by creating an empty `perch.portable` beside its executable **before launching it**. Neither release ZIP includes a database or test data.

An explicit folder overrides both defaults:

```powershell
& .\Perch.exe --data-dir 'D:\My Tasks'
```

The parent folder must already exist; Perch creates the final folder if necessary. Changing the data folder opens a separate task database; it does not migrate existing tasks.

## Use

Every app window can be resized. Narrow task windows move navigation above the workspace, calendars stack their month views, and fields and actions wrap to fit. Short windows scroll; keyboard focus brings controls into view. Dialogs resize too, with scrollable message text. Layouts follow the display's DPI scaling.

- Type a task and press Enter. Names can contain up to 240 UTF-16 code units.
- Click the checkbox or use Complete/Reopen. Star a task to mark it important.
- Select a task and choose Edit, or double-click its title. Save with Enter or cancel with Escape.
- Set an optional Gregorian task date using its checkbox and calendar, then choose an exact time (24-hour hours, minutes, and seconds). Add or edit a task to save its schedule; clear the date checkbox to remove it.
- Choose No reminder, At task time, or 5/15/30 minutes, 1 hour, or 1 day before. Reminders show a native dialog and sound while Perch is open, including minimized. Keep the app running to receive them on time; there is no background service or notification after exit. Missed reminders for unfinished tasks appear when Perch next opens, one at a time. Dismiss with OK; the task stays unfinished. Delivered reminders are saved and do not repeat unless you change the schedule.
- Task rows show their Gregorian date (YYYY-MM-DD), exact 24-hour time, and reminder setting. Times use the Windows local time zone, are stored as UTC instants, and display in the current Windows time zone. Local times skipped by a daylight-saving change are rejected; repeated times use Windows' conversion choice. A reminder time already in the past appears shortly after saving.
- Search matches literal text. `%`, `_`, quotes, HTML, Arabic, and emoji are treated as text. ASCII search is case insensitive; non-ASCII case folding is not provided by the Windows SQLite build.
- Use the **To-do lists** dropdown in the sidebar to switch between All tasks, Important, and Completed. Each choice shows its task count. Important contains unfinished starred tasks. Completed contains finished tasks. All tasks includes both.
- Delete offers one-step Undo. Undo is available for the most recent successful task change in the current session; it is not retained after closing the app.
- Lists larger than 128 tasks have Previous/Next page controls. Database reads, native controls, and accessibility objects remain bounded. Sidebar totals are shortened to thousands where necessary; accessible names and the main count retain the full number.
- Adding from a filtered or searched view opens All tasks and selects the new task so it is visible.

| Shortcut | Action |
| --- | --- |
| Ctrl+N | Start a new task |
| Ctrl+F | Focus search |
| F2 / Enter on a selected task | Edit |
| Space on a selected task | Complete or reopen |
| Ctrl+S on a selected task | Toggle important |
| Delete on a selected task | Delete |
| Ctrl+Z outside text fields | Undo the last task change |
| Escape | Cancel editing, or clear search |
| Ctrl+Left / Ctrl+Right in the task list | Previous / next page |

Text fields retain their standard Windows text undo behavior. Tab and Shift+Tab navigate the native controls.

## Built-in Gregorian and Hijri calendar

Choose **Calendar** in the sidebar to open parallel Gregorian and **Umm al-Qura** month views and a live clock showing seconds. The date grids work offline without a personal calendar or account. The header always identifies today's Gregorian and Hijri dates separately from the selected task date, and shows the local UTC offset. Obour uses the Cairo time zone; keep Windows set to Cairo for local task-time conversion.

Select a day in either view to highlight its corresponding Gregorian and Hijri dates. Browse each calendar with Previous/Next; use arrow keys on a day to move by a day or week. Type a Gregorian date as **YYYY-MM-DD** to jump to another year. Set the exact **HH:mm:ss** time, then choose **Use for task** to fill the current task composer. Add or save the task to keep the schedule. **Now** uses the Google-synchronized clock when available. Closing the window leaves the composer unchanged. Short windows scroll, including the actions; focused fields and buttons scroll into view.

Umm al-Qura uses bundled month data for **1900-04-30 through 2077-11-16** (1318–1500 AH), verified against Microsoft's `UmAlQuraCalendar`. Gregorian task scheduling remains available through 2999; outside the supported Hijri range, the app explicitly shows that Umm al-Qura is unavailable. It does not substitute Islamic civil dates. Calendar days change at local midnight.

Perch automatically contacts **Google Public NTP (`time.google.com`, UDP 123)** at startup and every five minutes while the app is running, including when minimized or the calendar is closed. It checks again after computer sleep or a Windows clock change. **Sync Google** retries immediately. If NTP is blocked, the clock can use Google's HTTPS response time, labeled as lower precision: HTTPS timestamps have one-second resolution, and network latency affects accuracy. Status text identifies successful Google synchronization, a retained earlier Google sample while offline, or computer-time fallback when no Google sample is available. Google sign-in is not required.

To set the Windows taskbar clock and date immediately, open **Calendar** and choose **Force sync Windows** beside the live clock. Perch gets fresh Google time and applies it to Windows even when the difference is less than a second. The selected task date and time are never used. If Windows asks for administrator approval, approve the prompt to allow this one correction. Perch refreshes the time after approval and checks the result. The status below the clock shows whether the sync succeeded, was canceled, or failed.

Automatic checks and **Sync Google** apply a correction when the clocks differ by at least two seconds (five seconds with HTTPS). They never prompt. If Windows requires permission for automatic corrections, run Perch as administrator. Both modes keep the existing Windows time zone and skip corrections when fresh Google time is unavailable. Task reminders use Windows system time and are rechecked when it changes. A forward correction can make missed reminders appear immediately.

## Prayer times

Open **Prayer times** in the sidebar, type your city in English, select a match and choose **Show prayer times**. Use a nearby city if yours is missing. The sidebar shows the next prayer and its local start time. Open the timetable for Fajr, Dhuhr, Asr, Maghrib and Isha, the time remaining and the city's current date and time. After Isha, the next prayer is tomorrow's Fajr.

Each prayer has an **أذان الشيخ علي الملا** reminder with an offline Adhan recording by Sheikh Ali Al Mulla, initially **15 minutes before**. In the timetable, choose Off or 5/10/15/30 minutes before; **Preview Adhan** tests the sound. Press OK in the reminder to stop playback and dismiss it. Keep Perch running, including minimized, to receive reminders. Delivery is saved so dismissed prayers do not repeat after restarting or moving the clock backward. Opening or resuming within the selected lead time still alerts; prayers that have already started are skipped. Windows volume and mute settings apply. If audio playback is unavailable, the reminder still appears with an explanation.

**Change location** lets you switch cities, choose a calculation method, select Standard or Hanafi Asr, or **Forget location**. Automatic uses the Egyptian method in Egypt, Umm al-Qura in Saudi Arabia, ISNA in the US and Canada, Karachi in Pakistan, India and Bangladesh, and Muslim World League elsewhere. Standard Asr is the default. Times are estimates for the city center. Check the method against your local mosque's timetable.

City search and prayer calculations run offline. Perch saves the selected city ID and calculation options in `prayer.ini` beside the task database, including on portable drives. No location is requested from Windows or sent over the network. The app uses its existing clock and the selected city's Windows time zone, including daylight-saving changes. It uses an angle-based rule for long summer twilight and shows when a full schedule is unavailable, such as during polar day.

## Stopwatch

Choose **Stopwatch** in the sidebar, or press **Ctrl+Shift+T**, to open an independent stopwatch window alongside your tasks.

- Start, pause, resume, and reset with an hours/minutes/seconds/centiseconds display. Reset asks before clearing elapsed time and laps.
- Record up to 1,000 laps, with individual lap times, cumulative split times, and best, slowest, and average lap statistics. History is paged in groups of 128.
- Copy results to the clipboard or export a CSV snapshot. Keep on top pins the window above other apps.
- In the stopwatch: **Space** starts/pauses/resumes, **L** records a lap, **R** resets, **Ctrl+C** copies, and **Ctrl+E** exports. Tab navigates controls; Enter activates the focused button.
- **Escape** or closing the stopwatch window hides it; reopen it from the sidebar to continue. Timing continues while hidden or minimized and includes computer sleep. Paused time is excluded. Changing the Windows clock does not change elapsed time.
- The session lasts while Perch is running. Closing Perch ends the stopwatch session; copy or export results before exiting.

## Scheduled shutdown and restart

Choose **Power schedule** in the sidebar, select **Shut down** or **Restart**, then choose any future date and time and click **Schedule shutdown** or **Schedule restart**. Times use the Windows local time zone and 24-hour hours/minutes. One power action can be scheduled at a time; cancel it before changing the action or time.

Keep Perch running; minimized is fine. Closing the power window or pressing Escape hides it and keeps the schedule active. Reopen it and choose **Cancel schedule** to cancel before execution. Exiting Perch cancels a pending schedule. Schedules are session-only and are not restored after exit.

At the chosen time, Perch forces shutdown or restart without a Windows warning or confirmation. Applications are closed forcibly, so unsaved changes can be lost. The schedule remains cancellable in Perch until execution; once submitted to Windows, it cannot be canceled. A missed time before the final minute after sleep or a forward clock change is skipped rather than executed late. The final minute uses an in-app elapsed-time countdown; sleeping during it cancels the schedule. The app does not wake the computer. Windows account policies must allow shutdown; permission errors appear in the scheduler. Local times skipped by daylight-saving changes are rejected; repeated times follow Windows' conversion choice.

## Build and test

The checked build was produced with MinGW GCC 6.3.0 on Windows 10. A MinGW-w64 toolchain with `g++` and `windres` on PATH is recommended for ongoing development. No packages are downloaded by the build.

```powershell
.\build.ps1 -Test -Package
```

This compiles an optimized, statically linked executable, runs the core tests against real Windows SQLite, and creates both the regular and USB portable release ZIPs. Build/test failures stop packaging. Packaging lists files explicitly and never bundles an existing data folder. Python is only needed for development tools, including icon generation, benchmark seeding, and the portable smoke check:

```powershell
python tools/verify-portable.py
```

The smoke check extracts the portable ZIP into disposable folders under `build/`, starts the packaged executable with an unrelated working directory, then checks database creation beside the executable and task persistence after relocating the whole folder. Its test tasks stay in disposable portable databases.

CMake is also configured for Windows toolchains:

```powershell
cmake -S . -B build/cmake
cmake --build build/cmake --config Release
ctest --test-dir build/cmake -C Release --output-on-failure
```

The CMake path and other compilers are provided for development and have not been verified in this environment.

Task databases upgrade automatically to schema version 3, preserving existing tasks. Older Perch versions cannot open an upgraded database.

## Optional Google Calendar

Open **Google Calendar** in the sidebar. Load a Google **Desktop app** OAuth client JSON file, connect in your browser, then enable automatic publishing. See the [setup guide](docs/GOOGLE_CALENDAR_SETUP.md).

Both Windows ZIPs include the full guide as **GOOGLE_CALENDAR_SETUP.txt**, beside the executable. It covers the Cloud project, Calendar API, OAuth consent/scopes, Desktop client, connection, test task, notifications, troubleshooting, portable moves, and setup for other users.

Perch publishes to a dedicated Perch calendar. A task due at 15:00 with a 15-minute reminder becomes a private/free 15:00 event with a 14:45 popup reminder. Edits update it; completion/deletion, removing the schedule, or disabling the reminder removes it. Undo/reopen reconciles the latest state. New exports with past reminders are skipped. Calendar edits are not imported.

Task saves work offline. Pending changes persist and retry while the app is running. Already-published Calendar reminders can alert after exit, subject to your device's notification settings. Local reminders remain enabled too. Disconnect leaves Calendar events in place. Portable databases carry pending work, but a different Windows account/computer requires sign-in again. Tokens stay in Windows Credential Manager and are excluded from the database and release files.

The [implemented architecture](docs/GOOGLE_CALENDAR_INTEGRATION.md) uses one lazy worker and three sync tables. Live validation on 5 December 2026 confirmed Google sign-in, task publication, and the event's five-minute reminder in Google Calendar. Actual timed notification delivery remains a device-specific check.

## Memory verification

The acceptance limit is **50,000,000 bytes of total process working set**, including the operating system's recorded lifetime peak. It is not the smaller private-working-set number shown by some Task Manager views. A manual clock correction that needs administrator approval briefly runs a second copy of Perch for that operation. The main process measurement excludes that copy.

To repeat the large-data check, use only the disposable development executable:

1. Create `build/perch.portable`, launch `build/Perch.exe` once, then close it.
2. Run `python tools/seed-benchmark.py` to add 10,000 clearly marked synthetic tasks to `build/data/tasks.db`.
3. Launch `build/Perch.exe` again and run:

```powershell
$appProcess = Get-Process -Name Perch
.\tools/measure-memory.ps1 -ProcessId $appProcess.Id -Seconds 180
```

While it runs, exercise paging, search, filters, task actions, window resizing, and accessibility inspection. The report includes the executable hash, sample count, private committed bytes, and the lifetime peak, so startup peaks are included even if sampling starts later. It fails when the process exceeds 50 MB. Benchmark data and reports remain under ignored `build/` and are never packaged.

See [verification results](docs/VERIFICATION.md) for the checked workload and limits. Memory is measured rather than guaranteed for every Windows build, display configuration, and future feature.

## Project layout

See [architecture](docs/ARCHITECTURE.md), [product requirements](PRODUCT.md), and [visual system](DESIGN.md). The original `To Do.html` is retained as a historical prototype; the executable does not load it or depend on Bootstrap.
