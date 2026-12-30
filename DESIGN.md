# Perch interface

One surface does everything: a notch at the top of the screen. Tasks, tools, settings and the question before exiting all open in it, at one size: a row of tabs and a row of content. The dock, once turned on, is the one other window: a bar at the bottom of the screen in the notch's colors. The **Glass** theme, beside Dark and Light, makes the notch and the dock clear: the screen behind shows through, blurred by Windows, under a neutral gray shade with no hue, deep enough for light text over a white window, with a sheen and a light rim along the top. Text, fields and buttons keep the dark theme's colors and stay sharp over the glass. Without Windows' transparency effects Glass is the dark theme, and high contrast always gets the solid look. Brand line: **A quiet place for what's next.**

## Palette

| Role | Light | Dark |
| --- | --- | --- |
| Canvas | `#F4F7F6` | `#101719` |
| Field: cards, entry and hover in the notch | `#E6ECEA` | `#1E282B` |
| Raised: secondary buttons, ring tracks and hover | `#D9E2DF` | `#2B373B` |
| Text | `#17211F` | `#F4F7F6` |
| Muted | `#55656A` | `#AAB8B8` |
| Divider | `#C6D1CE` | `#344043` |
| Notch and dock edge | `#A9B9B6` | `#708586` |
| Primary action | `#156E58`, hover `#105C49`, pressed `#0B493A` | `#80E5C5`, hover `#9CEDD4`, pressed `#68CDAE` |
| Selected: the chosen tab, card or switch | `#D3EDE4` | `#1C3631` |
| Disabled, and its text | `#E9EEEC`, `#6E7D7F` | `#161E20`, `#6E7D7F` |
| Cards at the lower right and sheets: surface, line | `#FFFFFF`, `#D6DFDD` | `#1E282B`, `#3A464A` |
| Heading of a sheet: field, text, muted | `#101719`, `#F4F7F6`, `#AAB8B8` | same |
| Important, on its field | `#8A550B` on `#F6E8D0` | `#FFC66C` on `#382D1E` |
| Danger, on its field | `#A33232` on `#F7E1DF` | `#FF9B92` on `#3A2423` |

What the notch shows, its sizes and its motion are in [the notch](docs/NOTCH.md). The notch, its tools and the dock read the same colors. A tool is the same color as the notch around it, so no edge shows between the two. Dark is the default. Both palettes live in `src/presentation/theme.h`. High contrast replaces them with Windows system colors.

## Rules

- Use Segoe UI at four sizes: 28 for the one number that matters, 18 for a heading, 15 for titles and 13 for the rest. Scale with display DPI. Use native controls, so keyboard and screen readers keep working.
- The notch is 760 × 164 and never taller. A tool gets 720 × 96: cards of 96, or two rows of 44, with 8 between them. Corners are 14 on tall cards, 12 on low ones and 10 on buttons and tabs.
- What does not fit goes on another page of the same size, with a track at the right edge. Nothing scrolls by itself. Put what people came for on the first page.
- One main button per screen, in the accent color. A switch is a card that shows On or Off.
- A tool has one header: back, its category, the category's tools as tabs, the pin and collapse. Back and Escape always return to the view it was opened from.
- A tool that sends something online says what and to whom before it is turned on.
- Short messages take the place of the tabs for a few seconds.
- Unsaved work is never lost by closing the notch or clicking elsewhere.
- Button icons are one family, drawn in VectorCraft: a 24-unit square, 2-unit round strokes, small solid accents and a soft tint inside closed shapes. They live in `resources/icons`; run `tools/generate-button-icons.py` after changing one. Each feature, setting and state has its own icon that shows what it does there; settings about the notch share a small screen with a notch in it. They are drawn at 18 to 22 units in the notch. High contrast leaves the tint out.
- Show focus on every control. Never rely on color alone.
- Nothing may overlap or be cut off at any width; `tests/app_tests.cpp`, `tests/companion_app_tests.cpp` and `tests/window_layout_tests.cpp` check this. To look at every screen in both themes and at four scales, run the first two with `PERCH_SNAPSHOTS` set to a folder and `PERCH_LOOKS` set to 1.
- Passive updates never take focus. Cards stack at the lower right, four at most.
- Motion explains a change and never delays it: the notch opens and closes, cards slide in, and a new screen fades in over the old one. Stepping aside and coming back, the notch slides through the top edge of the screen and the dock through the bottom edge, in 200 ms. Nothing lasts longer than 260 ms, except the logo's own short flight (see [branding](docs/BRANDING.md)). `motion.h` draws one frame per display refresh, rests when nothing moves and is skipped when Windows animations are off.
- Draw off screen, then show the finished picture. Nothing may flicker.
- Show actions where they apply. Time, reminder and repeat are dimmed until a task has a date, and a file's actions wait for a chosen file.
- Say what happened and what to do next. Keep drafts when a save fails.
