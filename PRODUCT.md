# Perch

A small, offline Windows task manager. The primary interaction is capturing a task quickly, then finding and finishing it without distraction.

## Requirements

- A real desktop executable for Windows 10/11.
- A 50,000,000-byte total working-set ceiling in the documented reference workload; verify release builds, including startup and interaction peaks.
- Persistent local tasks, editing, completion, important tasks, literal search, filters, and one-step undo.
- Optional task dates/times and per-task reminders at the task time or with a chosen lead time. Persist schedules and delivery state; suppress reminders for completed/deleted tasks and catch missed reminders on next launch.
- Modular code so future features do not couple storage, business rules, and drawing.
- Local tasks require no account or network. No embedded browser engine or runtime installer.
- A built-in calendar with parallel Gregorian and Umm al-Qura Hijri month views, synchronized day selection, an explicit live today display, a Google-synchronized clock, and task-time entry through seconds. Calendar grids work offline and independently of Windows calendar preferences. Google clock synchronization shows its source/status and does not change Windows time.
- Optional one-way publishing to an app-created Google Calendar, using task times and reminder lead times. Explicit connection/publishing opt-in, durable offline retries, safe Undo/deletion reconciliation, and Windows-protected sign-in.
- A ready-to-run USB portable ZIP that keeps tasks beside the executable and survives folder or drive-letter changes. Close the app before moving its folder or ejecting the drive.

## Scope

Windows first. The original HTML prototype is retained as a historical reference. Native reminders use a dialog while the app is open, including minimized. Optional Google Calendar reminders can alert independently once published; task changes require Perch to run and synchronize. No background service, two-way cloud sync, telemetry, or startup registration. Feature additions retain the measured memory budget. See docs/GOOGLE_CALENDAR_INTEGRATION.md and docs/GOOGLE_CALENDAR_SETUP.md.
