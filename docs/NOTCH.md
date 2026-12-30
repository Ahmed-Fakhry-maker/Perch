# Perch notch

The notch is the whole app. This page describes how it is laid out, what it shows and how it behaves. [Architecture](ARCHITECTURE.md#notch-and-reminder-cards) explains how it is built, and [the interface rules](../DESIGN.md) give its colors.

![The open notch](images/notch.png)

## One size

Open, the notch is always 760 × 164 at 96 DPI: one row of buttons and tabs, and one row of content. It never grows taller, so it covers at most a fifth of the screen. What does not fit goes on another page of the same height, or in another tab.

| Part | Size | Detail |
| --- | --- | --- |
| Closed | 160 × 42 idle, 200 × 44 for short activities | 11 px shoulders, 19 px bottom corners. Widens for long counts, timers and the title that is playing |
| Open | 760 × 164 | 14 px shoulders, 24 px bottom corners, 20 px inside on each side |
| Open on a screen under 820 px high | 760 × 144 | The same content with tighter margins above and below |
| Header | 36 high | Back and the title, or Perch's mark, then tabs, then buttons. Buttons are 36 × 36 |
| Content | 96 high | Cards of 96, or two rows of 44 with 8 between them |
| Task row | 32 high, three at a time | Circle, title, date and star |

On a narrow screen the notch takes the width there is: cards shrink, and tabs scroll to keep the chosen one in view. The numbers live in `src/presentation/compact_layout.h`.

## Where things are

| Place | What it holds |
| --- | --- |
| **Home** | The task field, two shortcuts or what is playing, and three tasks. Tabs switch between All, Today, Upcoming, Important and Completed |
| **Tasks** | New task and the four lists |
| **Day** | Focus, Timers, Stopwatch, Calendar, Weather, Water |
| **Prayer** | Prayer times, Prayer log, Tasbih, and a switch for suhoor and iftar times |
| **Files** | File shelf, clipboard history, downloads and screenshots |
| **PC** | Sound, Lyrics, Brightness, Wireless, System, Awake, Power |
| **Settings** | General, Notch, Reminders, Dock, Your data, About |

- The four squares at the top right open the six categories. Each category shows its tools as tiles with their state, such as **25 min** or **Off**.
- A tool shows its category as the title, and the other tools of that category as tabs, so a neighbor is one click away.
- **Back** and **Esc** return to where the tool was opened from. **Esc** on Home collapses the notch.
- **Pin** keeps a tool open while another app is used.
- The magnifier, or **Ctrl+K**, searches tools, settings and tasks, in three columns beside each other. It matches the start of any word, in English or Arabic. Complete words come before partial ones, and names before related words. A heading with a count shows the rest of its column.
- A track at the right edge means that there are more pages. The wheel, **Page Up** and **Page Down** move between them.

## Home

| State | What appears |
| --- | --- |
| Tasks | Three tasks, starred ones first, then the newest. A date shows beside the title. The full title is in the tooltip when it is cut |
| Something running | Focus, a stopwatch, a timer or a scheduled shutdown takes a shortcut's place and shows its time |
| Something playing | Its title and time with Previous, Play/Pause and Next, in place of the shortcuts |
| Typing | The review of what was typed takes the tasks' place |
| Nothing to do | A short message for that list |
| Not saved | A card says why, and the text stays in the field |

**Capture.** Perch reads the text after a short pause and shows the title, the date and the importance as chips. Click a chip to remove it and put its words back. **Keep original text** saves the sentence as typed. If only a day or a time was given, buttons offer to complete it. Perch asks before adding a task that already exists, and never sets a reminder by itself: **Remind me** is off until it is chosen. One Undo removes the whole new task. Reading works offline.

## Closed

Clicking the left side opens what is shown; **+** opens the task field. A task title never appears here. One activity shows at a time, the most urgent first:

1. The last minute before a scheduled shutdown or restart
2. A task that is due within five minutes, for three seconds
3. **Done**, for 900 ms after a task is finished
4. A timer that just ended, or a change of volume or charger
5. Files just added to the shelf
6. Focus or a break
7. A running stopwatch
8. A running timer, or low battery
9. What is playing, with its own buttons
10. A scheduled shutdown or restart
11. The next prayer, if it was turned on
12. Weather or system use, if they were turned on
13. The number of open tasks, or **All done**

`presentNotch` in `src/application/notch_presenter.h` holds this order. Timers use digits of one width, so the buttons stay still as seconds change.

**Reaching what is underneath.** With the pointer on the closed notch, **Ctrl** makes it see-through and lets clicks through until the pointer leaves. **Hide behind windows**, off at first, makes the closed notch step aside while the window in use covers it. A strip two pixels high along the top edge, as wide as the closed notch, brings it back after the pointer rests there for 120 ms, and it leaves 500 ms after the pointer does. A click on the strip is sent on to the window underneath, and the strip stays away for 800 ms so the next clicks get there too. An open notch stays, and a due task, an ended timer or the last minute before a shutdown shows it for four seconds. `NotchTuck` in `src/application/notch_tuck.h` holds these rules. **Hide notch** is on right-click. With several screens, the closed notch follows the one in use.

## Messages

- A result, such as where a backup was saved, takes the place of the tabs for a few seconds. If the notch is closed, a card shows it instead.
- Reminders are cards at the lower right. They never take the keyboard and never block each other.
- **Exit Perch** asks inside the notch, and only when something would be lost: a running timer, a scheduled shutdown or a task that is not saved.
- Questions that need an answer first, such as resetting the stopwatch, are a sheet below the notch.

## Movement

- The notch opens in 240 ms and closes in 170 ms, one frame per display refresh.
- Between two screens the new one fades in over the old one, and nothing moves.
- With Windows animations off, everything switches at once.
- Animation stops at rest. The bird's timer wakes once between flights.

## Keyboard and screen readers

- Every part is a native control with a name, also when it only shows an icon. States are part of the name, such as **Bluetooth, on**.
- **Tab** visits the header, then the content. Arrow keys move between tabs, tiles, results and tasks. **Enter** presses the main button.
- The keyboard goes to a tool's main control when it opens, and back to the previous app when the notch closes with **Esc**. A click elsewhere leaves it where the user clicked.
- A 2 px outline shows the focus. Color is never the only sign: a chosen tab, card or switch also changes its shape or text.
- High contrast uses system colors.

## Checks

See [verification](VERIFICATION.md) for what has been tested and what has not.
