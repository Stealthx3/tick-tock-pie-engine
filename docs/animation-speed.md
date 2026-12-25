<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Animation speed for the pie's effects

The shell settings list ("Animation speed") gives every animated effect its own speed, plus one **All effects** setting. The pie's effects are the engine's (themes#24). The engine reads the setting and hands it to the look. It never writes it: the shell's settings page does.

## Keys

In `~/.config/ticktockrc`:

| Group | Key | Effect (settings list) |
|---|---|---|
| `[Animation]` | `AllEffects` | Every effect; owned by the shell |
| `[Pie]` | `OpeningSpeed` | Pie opening |
| `[Pie]` | `ClosingSpeed` | Pie closing |
| `[Pie]` | `AimHighlightSpeed` | Aim highlight |
| `[Pie]` | `HubLabelSpeed` | Hub label |
| `[Pie]` | `SwapSpeed` | Home and context swap |
| `[Pie]` | `SubmenuSpeed` | Child rings and node chains (and the pie's regrow after a control) |
| `[Pie]` | `ZoomSpeed` | Pie zoom, and the change of form a zoom step can bring |

Each value is one of these steps; the case does not matter:

| Step | On the settings page | Factor on the duration |
|---|---|---|
| `off` | Disabled | 0, instant (also reduced motion) |
| `slower` | 0.5× | 2 |
| `standard` | 1× | 1 |
| `fast` | 1.5× | 2/3 |
| `faster` | 2× | 0.5 |
| `slow` | no longer offered, shown as 0.5× | 2 (was 1.5) |

The page's number is the speed, so 2× takes half the time (maintainer, 2026-12-16). The stored names are unchanged.

**Standard** is today's feel: the half-speed look of 29 November, with the look's durations as they are. A missing `[Pie]` key, or one that is not a step, follows `AllEffects`. A missing `AllEffects`, or one that is not a step, is Standard. The `[Pie]` keys are declared in `src/renderer/ticktock-pie.kcfg` (KConfigXT), and `[Animation]` belongs to the shell. The engine never writes either.

Controls (flip switches, detents, a coasting dial) are tick-tock-controls' effect, with its key `[Controls] ControlsSpeed` (controls#24, themes#27). The pie draws flip slices itself, so the engine reads that key too, read only, as the `controls` factor: `PlaceholderLook`'s flip follows it, or `AllEffects` when it is absent. The busy spinner is no control and follows `AllEffects`.

## Plasma's global speed

Plasma's own slider (System Settings, Animation speed) writes `kdeglobals` `[KDE] AnimationDurationFactor`, a number: 1 is standard, 0 instant, 2 twice as long. The engine reads it (the full config cascade, `KSharedConfig::openConfig("kdeglobals")`). The all-effects factor is, in this order:

1. `[KDE] AnimationDurationFactor` in `kdeglobals`, when set and a number (negative reads as 0). It wins over everything below.
2. Else the old `[Animation] AllEffects` step, unless `[Animation] MovedToPlasma` is `true`.
3. Else 1.

Plasma's KCM deletes its key when the slider goes back to 1×, so an unset key alone cannot tell "never moved" from "moved back to standard". `MovedToPlasma` is that marker; after it, `AllEffects` is ignored. The `[Pie]` and `[Controls]` keys are unchanged: present, they win; absent or not a step, they follow the factor above. The engine never writes `kdeglobals` or `MovedToPlasma`: tick-tock-themes does, once, after copying `AllEffects` over. `AllEffects` is never deleted.

## API

- **`AnimationSpeed`** (QML singleton, `org.ticktock.pieengine`): read-only factors `allEffects`, `opening`, `closing`, `aimHighlight`, `hubLabel`, `swap`, `submenu`, `zoom` and `controls`, with the signal `changed()`. It follows changes live through KConfigWatcher and through a watch on `ticktockrc` and on `kdeglobals` themselves, so a change written with no notice, or whose notice was lost (`kwriteconfig6 --notify`, tick-tock-table#119), applies between summons too, for effects such as the Table's lift (`followsAllEffectsWithoutNotify`). Every summon rereads the file as well.
- **`PieView.motionScale`:**
  - Negative (the default): follow the setting.
  - 0 or more: that factor for every effect. This is the host's override; tests use 0.
- **`PieView.effectiveMotionScale`:** the override, or the all-effects factor.
- **`PieView.speed`:** one factor per effect (the names above, and `controls`), each the override, its own setting, or the all-effects factor.
- **Looks** (`docs/looks.md`) receive `motionScale` (the effective one) and, if they declare it, `speed`. They multiply each effect's Standard duration by its factor. A theme's look applies these to its `Theme.animation` timings.

## Tests

- `renderer.rememberedzoom` `plasmaAnimationSpeed` and `plasmaAnimationSpeedIsLive`: Plasma's key wins; `AllEffects` honoured while it is absent and not moved; ignored after `MovedToPlasma=true`; a per-effect key still wins; a live `kdeglobals` change, with and without a notice, and the marker arriving through `ticktockrc`; the engine writes neither file.
- `renderer.rememberedzoom` `animationSpeedFollowsTheSetting`: Standard when nothing is set; `AllEffects`; one effect overriding it; case; a value that is not a step; every step's factor. It also checks that the engine wrote nothing.
- `renderer.pieview` `pieViewFollowsTheSpeedSetting`: the default follows the setting, and an override wins for every effect, including in the placeholder look's durations.
