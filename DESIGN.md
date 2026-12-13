# Perch interface

Mode: Operate. A personal Windows task manager with a clear split between navigation and work. Brand line: **A little less to do.**

## Palette

| Role | Hex | Use |
| --- | --- | --- |
| Ink | #202B3D | Sidebar |
| Ivory | #F7F4EE | Main workspace |
| White | #FFFFFF | Composer, search, task rows, primary button text |
| Text | #253247 | Main headings and task titles |
| Muted | #5E6978 | Secondary text on light surfaces |
| Line | #DEDCD5 | Input borders and dividers |
| Coral | #B84A38 | Primary action, app icon, focus accents |
| Blush | #F4E2DC | Selected task and pressed secondary action |
| Rail text | #F5F2EC | Sidebar wordmark and navigation |
| Rail muted | #B8C4D2 | Sidebar supporting text |
| Rail selected | #33465E | Current navigation background and rail divider |
| Mint | #A6E1CA | Active navigation text and completed checkbox fill |
| Success | #267158 | Checkmark inside mint completion fill |
| Amber | #956014 | Important task stars |
| Danger | #A33232 | Delete and error states |
| Hover | #EFE9E0 | Secondary hover and disabled scheduling fields |
| Coral hover | #A33C2C | Primary action hover |
| Coral pressed | #8D3123 | Primary action pressed |

The palette and shared geometric drawing primitives live in `src/presentation/theme.h`. The task workspace, stopwatch, menus, scheduling controls, and message dialogs consume this one palette. The generated multi-resolution checkmark icon uses the same coral and white. High contrast replaces brand colors with the Windows system palette, including the rail and completed states.

## Layout and interaction

- Native Segoe UI; 29 px main heading, 22 px wordmark, 15 px task titles, 12–14 px supporting copy and controls at 96 DPI. Scale with monitor DPI.
- Dark left rail groups All tasks, Important, and Completed into one native **To-do lists** dropdown, with counts and keyboard navigation. Its closed state uses the rail selection color; the popup uses the shared white surface and blush selection. Other tools follow beneath it. A divider replaces the redundant navigation eyebrow. Warm canvas holds white task rows; coral selection and mint completion have distinct meanings.
- Preserve the familiar sequence: heading and search, quick add, optional schedule and reminder, task list, actions, save status. Keep the existing compact-width rail and minimum window size.
- Crisp geometric icons, 9–11 px control/row radii, solid surfaces. No decorative animation, remote assets, gradients, or browser dependencies.
- Native accessible controls, visible focus, keyboard navigation, and high-contrast fallback remain part of the interface. Errors remain visible; no false saved indicator.
- Editing reuses the composer. Deletion offers one-step undo. Empty states distinguish a new list, completed work, no important tasks, and unmatched search. Never insert sample tasks into user data.
- White secondary buttons share a 9 px radius and neutral outline; disabled actions recede into the canvas. Primary actions remain coral through hover and press. Search and composer focus use coral outlines. Scheduling fields use the same white surfaces, spacing, and rounded outlines, with warm neutral disabled states.
- Reminder choices and task context menus use white surfaces, blush selection, and the same geometric icons. Their native controls retain keyboard behavior and accessible names. Date/time editing and the calendar popup, text selection, window chrome, and system file dialogs keep standard Windows rendering and behavior.
- About, reminders, startup errors, and stopwatch confirmations use the shared native message dialog: navy header, coral checkmark, ivory body, Segoe UI, and matching actions. Long content scrolls and remains selectable; Enter/Escape work without changing task completion. Reset confirmations default to Cancel.

## Compatibility

The visible app, executable, release archives, window class, and resources use Perch. Keep `%LOCALAPPDATA%\Daylight`, the `Local\Perch.Data.` mutex prefix, and support for `daylight.portable` as stable compatibility identities. New portable releases ship `perch.portable`.
