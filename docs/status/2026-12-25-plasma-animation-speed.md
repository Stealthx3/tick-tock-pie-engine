# The pie engine follows Plasma's animation speed (2026-12-25, branch `feat/plasma-animation-speed`)

Settings fold, phase 3 (plumbing only). `AnimationSpeed` now reads Plasma's global animation speed, `kdeglobals` `[KDE] AnimationDurationFactor`, as the all-effects factor, and still honours the old `[Animation] AllEffects`.

- **Order:** Plasma's key when set and numeric (negative reads as 0, 0 is instant); else `AllEffects`, unless `[Animation] MovedToPlasma` is `true`; else 1. Per-effect keys (`[Pie] ...Speed`, `[Controls] ControlsSpeed`) are unchanged and still win.
- **Live:** `kdeglobals` is followed like `ticktockrc`: a `KConfigWatcher` on group `KDE` plus a file watch (`RcFileWatch`), so a change with or without a notice applies. `MovedToPlasma` arriving through the `ticktockrc` watcher re-reads too.
- **Read only:** the engine never writes `kdeglobals` or `MovedToPlasma`; tick-tock-themes does the one-time copy. `AllEffects` is never deleted.
- **Tests** (`renderer.rememberedzoom`): `plasmaAnimationSpeed` and `plasmaAnimationSpeedIsLive` (Plasma's key wins; `AllEffects` honoured when unset and not moved; ignored after the marker; per-effect key wins; live change; nothing written). The tests use Qt's test-mode config folder, so `kdeglobals` is private.
- **Files:** `src/renderer/animationspeed.{h,cpp}`, `docs/animation-speed.md`, comments in `PieView.qml` and `ticktock-pie.kcfg`, `tests/rememberedzoom_test.cpp`.
- **Users:** no visible change: no label, page or layout. With nothing set in `kdeglobals` the pie behaves as before.

Open points: a non-numeric `AnimationDurationFactor` reads as unset (falls to step 2); the spec does not say. tick-tock-context-pies does not read `AllEffects` itself: it takes the speed from tick-tock-controls' `AnimationSpeed` (`org.ticktock.controls.desktop`), so it follows Plasma's key once that module does.

Interface needs: tick-tock-themes' `ThemeSettings` writes `kdeglobals` and `MovedToPlasma` (the copy). tick-tock-controls' `AnimationSpeed` needs the same change.
