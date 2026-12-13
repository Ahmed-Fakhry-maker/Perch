# Perch interface

Two surfaces share one identity: a charcoal notch for quick actions and a light or dark workspace for everything else. Brand line: **A quiet place for what's next.**

## Workspace palette

| Role | Light | Dark |
| --- | --- | --- |
| Rail | `#101719` | same |
| Canvas | `#F4F7F6` | `#181F21` |
| Surface | `#FFFFFF` | `#232C2F` |
| Text | `#17211F` | `#ECF1F0` |
| Muted | `#55656A` | `#A3B1B2` |
| Line | `#D6DFDD` | `#3A464A` |
| Primary action | `#156E58`, hover `#105C49`, pressed `#0B493A` | `#80E5C5`, hover `#9CEDD4`, pressed `#68CDAE` |
| Selected | `#D8EFE7` | `#22423B` |
| Hover and disabled | `#E6ECEA`, `#E9EEEC` | `#2F3A3E`, `#1D2527` |
| Rail text, muted, selected | `#F4F7F6`, `#AAB8B8`, `#263134` | same |
| Completed | `#80E5C5` with a `#101719` check | same |
| Important | `#956014` | `#FFC66C` |
| Danger | `#A33232` | `#FF9B92` |

Notch colors, sizes and motion are in [the notch plan](docs/NOTCH.md). Both palettes live in `src/presentation/theme.h`. High contrast replaces them with Windows system colors.

## Rules

- Use Segoe UI and scale with display DPI. Use native controls, so keyboard and screen readers keep working.
- Keep the order: heading and search, quick add, schedule, count and actions, list, status.
- Show focus on every control. Never rely on color alone.
- Navigation moves above the workspace below 760 DIP. Nothing may overlap or be cut off at any width; `tests/app_tests.cpp` and `tests/window_layout_tests.cpp` check this.
- Passive updates never take focus. Cards stack at the lower right, four at most.
- Motion explains a change and never delays it: the notch grows, cards slide in, rows glide to their new place, and scrolling eases. Nothing lasts longer than 260 ms. `motion.h` draws one frame per display refresh, rests when nothing moves and is skipped when Windows animations are off.
- Draw off screen, then show the finished picture. Nothing may flicker while a window is resized.
- Show actions where they apply. Date fields appear after **Schedule**, and task actions after a task is selected.
- Say what happened and what to do next. Keep drafts when a save fails.
