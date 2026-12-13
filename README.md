# Perch

**A quiet place for what's next.** Perch is a small, offline task manager for Windows with a notch at the top of your screen. Capture a task from any app, see what is due and reach every feature without opening the full window.

![The open notch with a running focus session, a stopwatch and three tasks](docs/images/notch.png)

## Run

Perch needs 64-bit Windows 10 (version 1607 or later) or Windows 11. There is nothing to install and no account.

1. Build it with `.\build.ps1 -Test -Package` (see [Build](#build)).
2. Open `dist\Perch\Perch.exe`, or extract `dist\Perch-Windows.zip` anywhere.

For a USB drive, use `dist\Perch-Portable-Windows.zip`. It keeps everything in a `data` folder beside the app.

**Coming from Tandone?** Perch offers to copy your tasks the first time it opens. Tandone and its data stay untouched, and both apps can run side by side.

## The notch

| Do this | Get this |
| --- | --- |
| Click the count | Your next three tasks, important first |
| Click **+** or press **Ctrl+Shift+N** in Perch | Quick capture |
| Click a circle or star | Complete a task or change its importance |
| Press **Esc** or click elsewhere | Collapse it. Your draft stays |
| Click the four dots or press **Ctrl+K** | All features |
| Click the list name | Switch to Today, Upcoming, Important or Completed |
| Use the arrows below the tasks, the wheel or **Page Down** | More tasks |
| Right-click a task | Start focus, edit, delete or open it |
| Right-click elsewhere | All features, open the workspace or hide the notch |

Collapsed, it never shows a task title. It shows one thing at a time, in this order: the last minute before a scheduled shutdown, a task due within five minutes, a finished task, focus or break, a running stopwatch, a scheduled shutdown, then your open count or next prayer.

### All features

The first screen has twelve tiles: today's tasks, focus, stopwatch, calendar, prayer times, power schedule, Google Calendar, the workspace, theme, backup, settings and help. Everything works while the workspace is closed.

![All features in the notch](docs/images/features.png)

Start typing to find anything else, such as `dark`, `export`, `startup` or the name of a task, in English or Arabic. Press **Enter** to open the first result, or use the arrow keys.

### Quick capture

Type naturally in English or Arabic, check the suggestions, then press Enter.

![Quick capture showing Meeting, tomorrow at 15:00, marked important](docs/images/capture.png)

| You type | You get |
| --- | --- |
| `Meeting tomorrow at 3pm #important` | Meeting, tomorrow at 15:00, important |
| `اجتماع غدًا الساعة ٣ مساءً #مهم` | اجتماع, tomorrow at 15:00, important |
| `Pick up coffee beans` | Exactly that |

Click a suggestion to remove it and put its words back. **Keep original text** saves the sentence as typed. Reminders are off until you choose **Remind me**. Perch asks before adding a task you already have.

To capture from any app, choose a shortcut under **Settings & data > Quick capture shortcut**. It is off by default.

### Focus

Click the clock in the notch, or right-click a task and choose **Start focus**. Sessions are 25 minutes with a 5-minute break, and a 15-minute break after four. Change any of them. Perch waits for you between intervals, pauses when the computer sleeps and keeps daily totals.

## Tasks

- Click **Schedule** to give a task a date, time, reminder and repeat: daily, weekdays, weekly or monthly. Completing a repeating task moves it to its next date.
- Switch between **All tasks**, **Today & overdue**, **Upcoming**, **Important** and **Completed**.
- Reminders appear as small cards with **Done**, **Snooze 10 min** and **Dismiss**. They never take over your keyboard or block each other.
- Click a row's circle, pencil, bin or star to complete, edit, delete or mark it important.
- **Ctrl+Z** undoes the last change, from either the notch or the window.

![The Perch workspace with a list of tasks](docs/images/workspace.png)

Perch follows your Windows light or dark setting. To choose one yourself, open **Settings & data > Appearance**.

![The same workspace in dark mode](docs/images/workspace-dark.png)

| Shortcut | Action |
| --- | --- |
| Ctrl+N / Ctrl+F | New task / search |
| Ctrl+K | All features in the notch |
| Ctrl+Shift+N | Quick capture in the notch |
| Ctrl+Shift+R | Go to the first reminder card |
| Ctrl+Shift+T | Stopwatch |
| F2, Space, Ctrl+S, Delete | Edit, complete, star, delete the selected task |
| Ctrl+Left / Ctrl+Right | Previous / next page of 128 tasks |

## Also included

- **Calendar.** Gregorian and Umm al-Qura Hijri months side by side, with a Google-synchronized clock.
- **Prayer times.** Offline times for your city, with an Adhan at prayer time or 5 to 30 minutes before. To use your own recording, save it as `adhan.mp3` in the data folder.
- **Google Calendar.** Optional one-way publishing. See the [setup guide](docs/GOOGLE_CALENDAR_SETUP.md).
- **Stopwatch** with laps and CSV export.
- **Power schedule** for one shutdown or restart. It closes apps by force, so save your work first.

## Closing and exiting

Closing the window keeps Perch running in the tray, so reminders, timers and the notch carry on. **Exit Perch** in the tray or the settings menu stops everything, and asks first when a timer or power schedule is active. Turn on **Start with Windows** in the same menu if you want reminders after every sign-in.

## Your data

Everything stays in `%LOCALAPPDATA%\Perch`, or in `data` beside a portable copy. **Settings & data** can back up, import and export your tasks to a spreadsheet. Perch also keeps a copy of the database before any upgrade changes it.

Once a day, Perch saves a copy in the `backups` folder there and keeps the last seven. If the task file is ever damaged, Perch offers to restore the newest good copy and keeps the damaged file beside it.

The network is used for two things: Google time for the clock, and Google Calendar if you connect it. When Google time is available and the Windows clock is off by two seconds or more, Perch corrects it if Windows allows that. Changes over five minutes must be confirmed over HTTPS first.

## Build

Install Visual Studio 2022 with **Desktop development with C++**, then run:

```powershell
.\build.ps1 -Test -Package
```

This compiles the app, runs every test, checks the executable's hardening and creates both ZIPs. To check the portable ZIP as well, run `python tools/verify-portable.py`.

The app is not code-signed, so Windows SmartScreen may ask before the first launch of a copied build.

More: [design](DESIGN.md), [architecture](docs/ARCHITECTURE.md), [notch plan](docs/NOTCH.md), [verification](docs/VERIFICATION.md), [third-party notices](resources/THIRD_PARTY_NOTICES.txt).
