<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# AnimationSpeed follows ticktockrc by file watch (2026-12-11)

On the Dell, tick-tock-table's reduced-motion lift still scaled. The cause: a `kwriteconfig6 --notify` of `[Animation] AllEffects=off` lost its notice, and the lift reads the engine's `AnimationSpeed` between summons, where nothing reread the file.

- `RcFileWatch` (`src/renderer/rcfilewatch.{h,cpp}`) holds the file watch from the remembered zoom (LW-78): it watches the file and its folder, so an atomic replace is followed too, and debounces. `RememberedZoom` now uses it; its behaviour is unchanged.
- `AnimationSpeed` uses it too, so `AllEffects`, the `[Pie]` speed keys and `ControlsSpeed` update with no notice and no summon.
- Test: `followsAllEffectsWithoutNotify` (renderer.rememberedzoom) writes `AllEffects` off, then standard, with no notice and no summon, and the factors follow both times.

Open points and interface needs: none new. tick-tock-table's e2e no longer needs to send the notice by hand (its call).
