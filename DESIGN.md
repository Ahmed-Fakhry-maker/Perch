# Perch interface

One surface does everything: a notch at the top of the screen that grows to fit the task at hand. Tools, the task editor and confirmations all open in it. The dock, once turned on, is the one other window: a bar at the bottom of the screen in the notch's colors. Brand line: **A quiet place for what's next.**

## Panel palette

| Role | Light | Dark |
| --- | --- | --- |
| Sheet heading | `#101719` | same |
| Canvas | `#F4F7F6` | `#101719` |
| Surface | `#FFFFFF` | `#1E272A` |
| Text | `#17211F` | `#ECF1F0` |
| Muted | `#55656A` | `#A3B1B2` |
| Line | `#D6DFDD` | `#3A464A` |
| Primary action | `#156E58`, hover `#105C49`, pressed `#0B493A` | `#80E5C5`, hover `#9CEDD4`, pressed `#68CDAE` |
| Selected | `#D8EFE7` | `#1C3631` |
| Hover and disabled | `#E6ECEA`, `#E9EEEC` | `#2B363A`, `#161E20` |
| Sheet heading text, muted, selected | `#F4F7F6`, `#AAB8B8`, `#263134` | same |
| Completed | `#80E5C5` with a `#101719` check | same |
| Important | `#956014` | `#FFC66C` |
| Danger | `#A33232` | `#FF9B92` |

Notch colors, sizes and motion are in [the notch plan](docs/NOTCH.md). Panels are the same color as the notch around them, so no edge shows between the two. Dark is the default. Both palettes live in `src/presentation/theme.h`. High contrast replaces them with Windows system colors.

## Rules

- Use Segoe UI and scale with display DPI. Use native controls, so keyboard and screen readers keep working.
- A tool has one header: back, its name, the pin and collapse. Back and Escape always return to the view it was opened from.
- The notch fits around what a tool needs, and scrolls only when the screen is too short.
- Unsaved work is never lost by closing the notch or clicking elsewhere.
- Button icons are one family, drawn in VectorCraft: a 24-unit square, 2-unit round strokes, small solid accents and a soft tint inside closed shapes. They live in `resources/icons`; run `tools/generate-button-icons.py` after changing one. Each feature, setting and state has its own icon that shows what it does there; settings about the notch share a small screen with a notch in it. High contrast leaves the tint out.
- Show focus on every control. Never rely on color alone.
- Nothing may overlap or be cut off at any width; `tests/app_tests.cpp` and `tests/window_layout_tests.cpp` check this.
- Passive updates never take focus. Cards stack at the lower right, four at most.
- Motion explains a change and never delays it: the notch grows, cards slide in, and a tool grows out of the view it came from. Nothing lasts longer than 260 ms, except the logo's own short flight (see [branding](docs/BRANDING.md)). `motion.h` draws one frame per display refresh, rests when nothing moves and is skipped when Windows animations are off.
- Draw off screen, then show the finished picture. Nothing may flicker while the notch changes size.
- Show actions where they apply. Date fields appear after **Schedule**, and task actions after a task is selected.
- Say what happened and what to do next. Keep drafts when a save fails.
