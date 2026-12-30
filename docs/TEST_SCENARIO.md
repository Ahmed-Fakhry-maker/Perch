# Test scenario: dock gestures, open on hover, the bird on the dock and settings in backups

One pass from A to Z through the features added on 30 December 2026. Run it on a copy of Perch started with
`--data-dir <disposable folder>`, never on your own tasks. The folder starts with this `settings.ini`:

```ini
[Perch]
Theme=2
ImportOffered=1
StartupOffered=1
[Extras]
Dock=1
Bird=1
DockPinned=C:\Windows\System32\charmap.exe|C:\Windows\System32\calc.exe
```

Open two Notepad windows before step H. Close the notch after each step unless the step says otherwise.

Last run: 30 December 2026, Windows 10 Pro 22H2 at 1920 by 1080 and 100%, with a script moving the real pointer and typing. All 26 steps passed.

| Step | Do | Expect | Result |
| --- | --- | --- | --- |
| **A** | In **Settings > Notch**, turn on **Open on hover** | The switch is on in place, like the other cards, and `NotchHover=1` is saved | Pass |
| **B** | Rest the pointer on the closed notch for a moment | It is still closed after 150 ms and open by 700 ms | Pass: closed at 150 ms, open at 700 ms |
| **C** | Move the pointer away | It stays open for a moment, then closes within about a second | Pass: open at 250 ms, closed at 1 s |
| **D** | Hover to open it, type a few letters in **Add a task**, then move away | It stays open, with the text kept | Pass: open after 1.3 s, "milk" kept |
| **E** | Hover to open it, click inside it, then move away | It stays open, as after a click | Pass: open after 1.3 s |
| **F** | Hold Ctrl and rest the pointer on the closed notch | It turns see-through and does not open | Pass: stayed closed after 0.9 s. How see-through it looked was not measured |
| **G** | Turn **Open on hover** off, then rest the pointer on the closed notch | It stays closed until clicked | Pass: closed after 1 s |
| **H** | Turn the mouse wheel down over Notepad in the dock | The other Notepad window comes to the front | Pass |
| **I** | Turn the wheel down again | The first Notepad window comes back | Pass |
| **J** | Turn the wheel up | The other window again: up goes back | Pass |
| **K** | Turn the wheel over a program that is not open | Nothing happens | Pass: the front window did not change |
| **L** | Right-click the dock's empty end | A menu with **Dock settings** and **Exit Perch** | Pass |
| **M** | Choose **Dock settings** | The notch opens on the Dock settings | Pass |
| **N** | Right-click a program in the dock | Its own menu, as before, not the empty-part menu | Pass: its windows, New window, Keep in the dock, Close all 2 windows, Dock settings |
| **O** | In the bird's settings (**Perch bird**), turn on **Sit on the dock** | The bird leaves the notch and perches on the dock's left end; `BirdOnDock=1` | Pass |
| **P** | Turn **Sit on the dock** off | The bird is back on the notch | Pass |
| **Q** | Drag the bird from the closed notch to the bottom of the screen | A bird follows the pointer; it lands on the dock with no message | Pass: no message card |
| **R** | Drag the bird from the dock and let go in the middle of the screen | It goes back to the dock | Pass |
| **S** | Drag the bird from the dock to the top of the screen | It goes back to the notch | Pass |
| **T** | Click the bird on the closed notch without moving | The notch opens, as any click on it does | Pass: the notch opened and the bird stayed |
| **U** | Turn the dock off, then drag the bird down | A message says to turn on the dock first, and the bird stays on the notch | Pass |
| **V** | Turn the dock on, put the bird on the dock, then turn the dock off | The bird is back on the notch; turning the dock on puts it back on the dock | Pass: compared in close-ups of the notch |
| **W** | **Back up tasks** to `b.db` | `b.db` and `b.settings.ini` are saved, and the message says the settings are beside it | Pass |
| **X** | Choose the Light theme, then **Import tasks** from `b.db` and choose **Cancel** at the question | Nothing about the settings changes and no restore waits | Pass |
| **Y** | **Import tasks** from `b.db` again and choose **Bring them back** | A message says the settings come back at the next start; `settings-restore.ini` waits | Pass |
| **Z** | Exit Perch from the dock's empty-part menu and start it again | Perch closes, then starts Dark again, and `settings-before-restore.ini` holds the Light settings | Pass: Dark again, with the bird on the dock as in the backup |
