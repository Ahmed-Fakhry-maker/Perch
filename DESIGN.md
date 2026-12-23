# Perch interface

One surface does everything: a notch at the top of the screen that grows to fit the task at hand. Tools, the task editor and confirmations all open in it. The dock, once turned on, is the one other window: a bar at the bottom of the screen in the notch's colors. Brand line: **A quiet place for what's next.**

## Panel palette

| Role | Light | Dark |
| --- | --- | --- |
| Sheet heading | `#101719` | same |
| Canvas | `#F4F7F6` | `#101719` |
| Field: cards, entry and hover in the notch | `#E6ECEA` | `#1E282B` |
| Raised: secondary buttons and ring tracks | `#D9E2DF` | `#2B373B` |
| Panel surface | `#FFFFFF` | `#1E282B` |
| Text | `#17211F` | `#F4F7F6` |
| Muted | `#55656A` | `#AAB8B8` |
| Divider | `#C6D1CE` | `#344043` |
| Panel line, notch and dock edge | `#D6DFDD`, `#A9B9B6` | `#3A464A`, `#708586` |
| Primary action | `#156E58`, hover `#105C49`, pressed `#0B493A` | `#80E5C5`, hover `#9CEDD4`, pressed `#68CDAE` |
| Selected | `#D3EDE4` | `#1C3631` |
| Hover and disabled | `#E6ECEA`, `#E9EEEC` | `#2B373B`, `#161E20` |
| Sheet heading text, muted, selected | `#F4F7F6`, `#AAB8B8`, `#263134` | same |
| Completed | `#80E5C5` with a `#101719` check | same |
| Important, on its field | `#8A550B` on `#F6E8D0` | `#FFC66C` on `#382D1E` |
| Danger, on its field | `#A33232` on `#F7E1DF` | `#FF9B92` on `#3A2423` |

Notch sizes and motion are in [the notch plan](docs/NOTCH.md). The notch, its panels and the dock read the same colors. Panels are the same color as the notch around them, so no edge shows between the two. Dark is the default. Both palettes live in `src/presentation/theme.h`. High contrast replaces them with Windows system colors.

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
