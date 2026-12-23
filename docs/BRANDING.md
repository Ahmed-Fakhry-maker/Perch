# Perch

A perch is a small resting place at the top of something, with a good view. That is the notch: always there, out of the way, showing what's next.

The logo is a small bird with raised wings above its perch, in seafoam and aqua on a charcoal tile. It looks right, toward what's next. At 24 pixels and below the bird fills more of the tile and its eye gets larger. On a light background and in high contrast it is drawn in one color, with a gap around the near wing.

It moves by itself: two wing beats and a small hop, a light along the perch, a blink, then rest. A flight lasts 1.5 seconds and starts every 4.2 seconds. The tray icon, the notch, Perch's dialogs and the website's bird all move. Windows cannot animate a program's icon on the desktop, in the Start menu or in File Explorer, so those show the bird at rest. In the app the bird also rests when Windows animations are off, in battery saver, on the lock screen and while a full-screen app is in front.

`resources/logo.svg` is the only drawing, made in VectorCraft on a 100-unit square. Keep its shape names: the wings, body, eye and perch move separately. Run `tools/generate_icon.py` after changing it. That writes `resources/app.ico`, the curves and colors the app draws, and the website's bird. The movement is in `src/presentation/logo.cpp`, and again in the generator for the website. Keep the logo for the brand: a check means a completed task and nothing else.

Perch began as a copy of Tandone and is a separate app. It has its own data folder, window classes, instance lock, startup entry and portable marker, so both can run on one computer.

No trademark or domain search has been done for the name.
