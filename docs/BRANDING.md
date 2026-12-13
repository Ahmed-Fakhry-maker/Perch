# Perch

A perch is a small resting place at the top of something, with a good view. That is the notch: always there, out of the way, showing what's next.

The mark is a small bird resting on a perch, in seafoam on charcoal. It is one solid shape, so it stays clear at 16 pixels, where the wing is left out and the perch gets thicker. The bird looks right, toward what's next.

`tools/generate_icon.py` draws `resources/app.ico` at every size. `brandMark` in `src/presentation/theme.h` draws the same curves in the notch, the workspace and dialogs. Change both together. Keep the mark for the brand: a check means a completed task and nothing else.

Perch began as a copy of Tandone and is a separate app. It has its own data folder, window classes, instance lock, startup entry and portable marker, so both can run on one computer.

No trademark or domain search has been done for the name.
