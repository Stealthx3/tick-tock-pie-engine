## Animation speed steps as numbers: in review (branch `speed-steps`)

The maintainer asked that the settings panel "quantify animation speed changes" as 0.5×, 1×, 1.5×, 2× and disabled (2026-12-16). The number is the speed, so 2× takes half the time. The stored names do not change.

- `AnimationSpeed::factorOf` now reads `fast` (1.5×) as 2/3 of the standard duration; it was 0.75. `slow` is no longer offered, so an old stored one is read as 0.5×, twice the duration; it was 1.5. `off`, `faster`, `standard` and `slower` are as before.
- Works with older and newer versions of the other components: only these two factors differ between them.
- Test: `renderer.rememberedzoom`: every step, an old stored `slow`, and changes while it runs. `docs/animation-speed.md` has the new table.
- Open points: none. Interface needs: none. The panel itself is in tick-tock-themes.
