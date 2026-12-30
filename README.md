# Perch

**A quiet place for what's next.** Perch is a small, offline task manager for Windows with a notch at the top of your screen. Capture a task from any app, see what is due and do everything else in the same place. There is no other window.

**[Website and download](https://perch-notch.web.app)**, also [in Arabic](https://perch-notch.web.app/ar/).

![The open notch with a task field, a running focus session and stopwatch, and three tasks](docs/images/notch.png)

## Install

Perch needs 64-bit Windows 10 (version 1607 or later) or Windows 11. No account and no administrator password.

1. Get `PerchSetup.exe` from the [website](https://perch-notch.web.app) or the [releases page](https://github.com/Ahmed-Fakhry-maker/Perch/releases), or build it with `.\build.ps1 -Installer` (see [Build](#build)).
2. Open it and choose **Install**. If Windows shows "Windows protected your PC", choose **More info**, then **Run anyway**: Perch is not code-signed.
3. Open Perch from its icon on the desktop.

Installing a newer version keeps your tasks and settings. To remove Perch, exit it, then use **Settings > Apps** in Windows. Your tasks stay in `%LOCALAPPDATA%\Perch` until you delete that folder.

To run it without installing, extract `dist\Perch-Windows.zip` anywhere and open `Perch.exe`. For a USB drive, use `dist\Perch-Portable-Windows.zip`. It keeps everything in a `data` folder beside the app.

**Coming from Tandone?** Perch offers to copy your tasks the first time it opens. Tandone and its data stay untouched, and both apps can run side by side.

## The notch

| Do this | Get this |
| --- | --- |
| Click the count | Your tasks, three at a time, important first |
| Click **+** or press **Ctrl+Shift+N** in Perch | Quick capture |
| Click a circle or star | Complete a task or change its importance |
| Press **Esc** or click elsewhere | Collapse it. Your draft stays |
| Click the four squares | All tools and settings, in six categories |
| Click the magnifier or press **Ctrl+K** | Search tools, settings and tasks |
| Click a tab above the tasks | Switch to Today, Upcoming, Important or Completed |
| Use the wheel or **Page Down** | More tasks |
| Click a task's title | Open it with every detail |
| Press **Ctrl** with the pointer on the closed notch | See through it and click what's underneath |
| Right-click a task | Start focus, edit, complete, mark important or delete it |
| Right-click elsewhere | New task, search, hide the notch or exit |
| Drag files onto the notch | Keep them on the file shelf |

Collapsed, it never shows a task title. It shows one thing at a time, in this order: the last minute before a scheduled shutdown, a task due within five minutes, a finished task, a timer that just ended or a change of volume or charger, files just added to the shelf, focus or break, a running stopwatch, a running timer or low battery, the video or audio that is playing, a scheduled shutdown, your next prayer, then the weather or system use if you chose to show them, or your open count.

**What's playing.** When a browser or player plays something, the notch shows its title with the minutes and seconds played and the total, such as `01:23 / 04:56`. **Previous**, **Play/Pause** and **Next** appear right in the closed notch, beside the title, so you never have to open it. Clicking them leaves the keyboard with the app you are using. Previous and Next are dimmed when the app offers no other track, as with a single video. Paused from the notch, the buttons stay for ten minutes so you can play it again; paused elsewhere, they leave after 30 seconds. Something more urgent, such as focus or the stopwatch, takes the closed notch first; the open notch always has the same buttons. This needs Windows 10 version 1809 and an app that uses the Windows media controls, as Chrome, Edge and Spotify do. Some apps give no time, so only the title appears. Turn it off with **Now playing** in **Settings > Notch**.

**Out of your way.** The closed notch stays on screen, also over maximized windows and full-screen apps. To reach a tab or button under it, put the pointer on the notch and press **Ctrl**. The notch turns see-through and your clicks go to what's underneath. You can let go of Ctrl before you click. It turns solid again when the pointer leaves. Some games take over the whole display and still cover it.

**Hide behind windows.** To have the notch step aside instead, turn on **Hide behind windows** in **Settings > Notch**. While a window covers the closed notch, such as a maximized browser, the notch hides. Rest the pointer at the top edge of the screen, where the notch was, to bring it back; it hides again a moment after the pointer leaves. A click on that edge goes to the tab or title bar underneath. The notch also comes back by itself for a few seconds when a task is due, a timer ends or a shutdown is a minute away, and opening it with a shortcut works as usual.

**Open on hover.** Turn on **Open on hover** in **Settings > Notch** to open the closed notch by resting the pointer on it for a moment. It closes again when the pointer leaves, unless you clicked or typed in it.

The notch also stays above other always-on-top windows, such as a picture-in-picture video, but never above menus, tooltips or the taskbar. With several screens, the closed notch moves to the top of the screen you are working on. Turn that off with **Follow screen** in **Settings > Notch**.

**File shelf.** Drag files or folders from Explorer, a browser's downloads or another app onto the notch. It confirms **Added to the shelf**; click it to see them. Choose **Files > Shelf** any time. From there, drag files out into any app, or open them, show them in their folder or remove them. The shelf only remembers where each file is: it never copies or moves it, and forgets files that are deleted. It holds 40 files and is saved in `shelf.txt` in the data folder.

### All tools

The four squares open six categories. Each tile shows its tool's state.

![The Day category in the notch](docs/images/features.png)

| Category | Tools |
| --- | --- |
| Tasks | New task, Today, Upcoming, Important, Completed |
| Day | Focus, Timers, Stopwatch, Calendar, Weather, Water |
| Prayer | Prayer times, Prayer log, Tasbih, Suhoor and iftar |
| Files | Shelf, Clipboard, Screenshot, Copy text, Downloads |
| PC | Sound, Lyrics, Brightness, Wireless, System, Awake, Power |
| Settings | General, Notch, Reminders, Dock, Your data, About |

Or click the magnifier and type, such as `dark`, `export`, `startup` or the name of a task, in English or Arabic. Tools, settings and tasks show beside each other. Press **Enter** to open the first result, or use the arrow keys. When more match than fit, the count above them shows the rest.

Each tool opens inside the notch, which stays the same size. The other tools of its category are tabs beside its name. When there is more than fits, a bar at the right edge shows it: use the wheel or **Page Down**. **Back** or **Esc** returns to where you were. Clicking another app closes the notch; click it again within two minutes to return to the same tool. The pin keeps a tool open while you work elsewhere.

### Quick capture

Type naturally in English or Arabic, check the suggestions, then press Enter.

![Quick capture showing Meeting, tomorrow at 15:00, marked important](docs/images/capture.png)

| You type | You get |
| --- | --- |
| `Meeting tomorrow at 3pm #important` | Meeting, tomorrow at 15:00, important |
| `اجتماع غدًا الساعة ٣ مساءً #مهم` | اجتماع, tomorrow at 15:00, important |
| `Pick up coffee beans` | Exactly that |

Click a suggestion to remove it and put its words back. **Keep original text** saves the sentence as typed. Reminders are off until you choose **Remind me**. Choose **Details** for a repeat or another reminder time. Perch asks before adding a task you already have.

To capture from any app, choose a shortcut under **Settings > General > Quick capture shortcut**. It is off by default.

### Focus

Click **Focus** in the notch, or right-click a task and choose **Start focus**. Sessions are 25 minutes with a 5-minute break, and a 15-minute break after four. Change any of them. Perch waits for you between intervals, pauses when the computer sleeps and keeps daily totals.

## Tasks

![A task open in the notch with its date, time, reminder and repeat](docs/images/editor.png)

- Click a task's title, or **+** with nothing typed, to set its date, time, reminder, repeat and importance. Completing a repeating task moves it to its next date.
- Unsaved changes are kept when the notch closes, and it opens on them next time. Perch warns before you leave without saving.
- Switch between **All**, **Today** (with what is overdue), **Upcoming**, **Important** and **Completed** with the tabs above the tasks.
- Reminders appear as small cards with **Done**, **Snooze 10 min** and **Dismiss**. They never take over your keyboard or block each other.
- **Ctrl+Z** undoes the last change.

Perch is dark by default. Choose **Light**, **Glass** or **Match Windows** in **Settings > General**. **Glass** is clear: the notch and the dock let the screen behind show through, blurred, without coloring it.

![The same task in the light theme](docs/images/editor-light.png)

These shortcuts work while the notch is open:

| Shortcut | Action |
| --- | --- |
| Ctrl+N | New task with every detail |
| Ctrl+K or Ctrl+F | Find any feature, setting or task |
| Ctrl+Shift+N | Quick capture |
| Ctrl+Shift+R | Go to the first reminder card |
| Ctrl+Shift+T | Stopwatch |
| Up / Down, Page Up / Page Down | Move between tasks and pages |
| F2, Space, Ctrl+S, Delete | Edit, complete, star, delete the chosen task |
| Ctrl+Enter while typing | Open the text with every detail |

## Also included

- **Calendar.** Each day with its Gregorian and Umm al-Qura Hijri date, two weeks at a time, with a Google-synchronized clock.
- **Prayer times.** Offline times for your city, with an Adhan at prayer time or 5 to 30 minutes before. **Prayer time reminders** in **Settings > Reminders** turns them off and on. To use your own recording, save it as `adhan.mp3` in the data folder.
- **Surat Al-Kahf every Friday.** A card at 09:00 in your city stays until you choose Done, or until Maghrib. Turn it off in **Settings > Reminders**.
- **Stopwatch** with laps and CSV export.
- **Power schedule** for one shutdown or restart. It closes apps by force, so save your work first.

## More tools

Each one has a tile in its category. You can also search for its name, such as `timer`, `sound` or `weather`. Those marked *off at first* do nothing until you turn them on.

- **Tasbih** with a target, the after-prayer 33, 33 and 34, and Undo. Add your own phrases to `adhkar.txt` in the data folder.
- **Prayer log.** Mark each prayer by day, with the week and your streak.
- **Suhoor and iftar times** in the closed notch during Ramadan, which can start a day earlier or up to two days later to follow local sighting. Diyanet, Kuwait, Qatar and Tehran join the prayer methods, chosen automatically in those countries.
- **Timers.** Up to eight, typed as `5`, `90s`, `1h30` or `1:30`. The soonest shows in the closed notch.
- **Water reminders** between the times you choose, and **Keep awake**, with or without the screen.
- **System.** Processor, memory, network and free space on each drive. Perch warns at 20% and 10% battery.
- **Sound, Brightness, Wi-Fi and Bluetooth.** Change the output or mute the microphone for every app. While an app uses the microphone or camera, a small dot shows in the closed notch.
- **Clipboard history**, *off at first*. The last 30 texts you copied, in memory only. Text that password managers mark as private is never kept.
- **Download notices**, *off at first*. A card when a download finishes, to open it or keep it on the shelf.
- **Screenshot** and **Copy text from the screen.** Windows reads the text on this computer.
- **Share** files from the shelf through Windows.
- **Weather**, *off at first*. Now, today and the next two days for your prayer city.
- **Lyrics**, *off at first*. The line being sung replaces the song's title in the closed notch.
- **Perch bird**, *off at first*. Perch's bird sits at the left of the closed notch. It sleeps at night, listens to music and cheers when you finish a task. It only repeats what the notch already says. Turn on **Sit on the dock** in its settings, or drag it down to the dock, to have it perch there instead; drag it up to bring it back.
- **Dock**, *off at first*. Your programs at the bottom of the screen, with previews of their windows. Drag a kept program to change its place. Turn the mouse wheel over a program to go through its windows. Right-click an empty part of the dock for its settings or to exit. When it steps aside, rest the pointer on the bottom edge of the screen to bring it back. It can also hide the Windows taskbar while it shows. Perch puts the taskbar back when the dock goes or Perch closes, even unexpectedly.

## Closing and exiting

Reminders, timers and power schedules carry on while the notch is closed or hidden. If you hide the notch, the Perch icon near the clock opens it again. **Exit Perch**, in **Settings > General**, the tray menu or on right-click, stops everything, and asks first when something is running or unsaved. Turn on **Start with Windows** in **Settings > General** if you want reminders after every sign-in.

## Your data

Everything stays in `%LOCALAPPDATA%\Perch`, or in `data` beside a portable copy. **Settings > Your data** can back up, import and export your tasks to a spreadsheet. A backup keeps your settings beside it, such as the theme and the dock's programs, and importing it offers to bring them back the next time Perch starts. Perch also keeps a copy of the database before any upgrade changes it.

Once a day, Perch saves a copy in the `backups` folder there and keeps the last seven. If the task file is ever damaged, Perch offers to restore the newest good copy and keeps the damaged file beside it.

The network is used for Google time for the clock. Two tools use it only once you turn them on: **Weather** sends the location of your prayer city to Open-Meteo, and **Lyrics** sends the title, singer, album and length of the music that plays to LRCLIB. Neither needs an account. When Google time is available and the Windows clock is off by two seconds or more, Perch corrects it if Windows allows that. Changes over five minutes must be confirmed over HTTPS first. The [privacy policy](https://perch-notch.web.app/privacy/) has the details, and the installer shows it before installing.

## Build

Install Visual Studio 2022 with **Desktop development with C++**, then run:

```powershell
.\build.ps1 -Test -Package
```

This compiles the app, runs every test, checks the executable's hardening and creates both ZIPs. To check the portable ZIP as well, run `python tools/verify-portable.py`.

For the installer, also install Inno Setup 6 (`winget install --id JRSoftware.InnoSetup -e --scope user`) and run `.\build.ps1 -Test -Installer`. It creates `build\installer\PerchSetup.exe` and leaves `dist` alone. `python tools/verify-installer.py` then installs, updates and uninstalls a test copy with disposable data. It stops if Perch is already installed.

The website is plain HTML in `website`, in English and Arabic. Run `python tools/verify-website.py` after changing it. `firebase.json` holds its hosting settings.

GitHub Actions runs the same build on every push to `main`, every pull request and every `v*` tag (`.github/workflows/build.yml`). Each run keeps `Perch.exe` and `PerchSetup.exe` as a download on its page.

The app is not code-signed, so Windows SmartScreen may ask before the first launch of a copied build.

More: [user guide](docs/USER_GUIDE.html), [design](DESIGN.md), [architecture](docs/ARCHITECTURE.md), [the notch](docs/NOTCH.md), [verification](docs/VERIFICATION.md), [third-party notices](resources/THIRD_PARTY_NOTICES.txt).

## Code signing policy

Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).

This starts once SignPath Foundation accepts Perch. Until then, Perch's files are not signed. Only files that GitHub Actions builds from the source code in this repository are signed, and each release is approved by hand before it is signed.

- Committers and reviewers: [Ahmed Fakhry](https://github.com/Ahmed-Fakhry-maker)
- Approvers: [Ahmed Fakhry](https://github.com/Ahmed-Fakhry-maker)
- Privacy: see the [privacy policy](https://perch-notch.web.app/privacy/).

## License

Perch is released under the [MIT License](LICENSE). It includes picojson, whose license is in [third-party notices](resources/THIRD_PARTY_NOTICES.txt).

