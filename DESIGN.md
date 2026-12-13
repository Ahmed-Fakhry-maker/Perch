# Perch interface

Two surfaces share one identity: a charcoal notch for quick actions and a light workspace for everything else. Brand line: **A quiet place for what's next.**

## Workspace palette

| Role | Hex |
| --- | --- |
| Rail | `#101719` |
| Canvas | `#F4F7F6` |
| Surface | `#FFFFFF` |
| Text | `#17211F` |
| Muted | `#55656A` |
| Line | `#D6DFDD` |
| Primary action | `#156E58`, hover `#105C49`, pressed `#0B493A` |
| Selected | `#D8EFE7` |
| Hover and disabled | `#E6ECEA`, `#E9EEEC` |
| Rail text, muted, selected | `#F4F7F6`, `#AAB8B8`, `#263134` |
| Completed | `#80E5C5` with a `#101719` check |
| Important | `#956014` |
| Danger | `#A33232` |

Notch colors, sizes and motion are in [the notch plan](docs/NOTCH.md). Both palettes live in `src/presentation/theme.h`. High contrast replaces them with Windows system colors.

## Rules

- Use Segoe UI and scale with display DPI. Use native controls, so keyboard and screen readers keep working.
- Keep the order: heading and search, quick add, schedule, list, actions, status.
- Show focus on every control. Never rely on color alone.
- Navigation moves above the workspace below 760 DIP. Nothing may overlap or be cut off at any width; `tests/app_tests.cpp` and `tests/window_layout_tests.cpp` check this.
- Passive updates never take focus. Cards stack at the lower right, four at most.
- Motion belongs to the notch only, ends by itself and is skipped when Windows animations are off.
- Say what happened and what to do next. Keep drafts when a save fails.
