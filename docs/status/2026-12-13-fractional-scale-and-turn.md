<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Fractional scale and the rotating pull's frame cost (2026-12-13, branch fractional-scale-and-turn)

From the maintainer's workstation test of the release candidate: two screens with mixed scaling (3440×1440 at 1.25 beside 1920×1080 at 1, offset), an RTX 4090 at 120 Hz. "Sometimes the slices render unevenly", "text is weirdly jagged in some places", and the pie's rotation during a destructive pull is slow.

## Uneven slices and jagged text

- **What the engine draws is even and smooth at fractional scales.** I rendered both looks (PlaceholderLook and the installed Ember) on the Dell at device pixel ratios 1.25, 1.5 and 1.75, grabbed at device pixels, on a screen offset like the workstation's, from a summon point between pixels. The slices are within about 0.3° of each other, and borders and text are anti-aliased. On a single nested KWin output at 1.25, the home pie's layer surface takes fractional scaling (`wp_fractional_scale_v1` preferred scale 150/120, a viewport), and its eight slices are within 0.4° of each other.
- **One engine fix:** PlaceholderLook snapped icons, the hub and plates to whole logical pixels (audit PE-14). At 1.25 those are not whole device pixels, so the hub could sit up to 0.6 device px off the wedges' centre. It now snaps to device pixels.
- **Two nested outputs at mixed scales** (1 at 0,72 and 1.25 at 1720,0): my probe's second summon was a close (HS-18: `SummonAt` with a pie open closes it), so it didn't test a pie on the 1.25 screen. home-search reruns it. What it did show: KWin gives the 1.25 output to clients as integer `wl_output.scale(2)`. A pie surface there without `wp_fractional_scale_v1` is rendered at 2× and downscaled by 0.625, which gives exactly jagged text and uneven thin lines. The pie surface lives in each host, not in the engine: routed through integration.
- Test: `renderer.fractional-scale-1.25`, `-1.5` and `-1.75` (new `fractionalscale_test.cpp`). It checks even slices within a pixel and a half, anti-aliased borders, the hub on the wedges' centre within 1.5 device px, and anti-aliased hub text.

## The rotating pull's frame cost

Every pull move, and every frame of the 360 ms ease back, re-emitted `PieController.levels`: a full rebuild in C++, conversion to JavaScript, and every slice binding in the look evaluated again.

- `levels` is built once per change and cached, not once per read.
- **Transform mode** (`ringTurnTransform`, `ringTurn`, `ringTurnLevel`; `docs/looks.md`): for a look that declares `turnsRingByTransform`, `levels` keeps the slices' own angles. The turn is one property, and the look turns the ring with one `Rotation`, labels and icons turned back. Moves after the first and the ease back emit only `ringTurnChanged()`. Hit testing is unchanged. PlaceholderLook declares it; ThemedLook (themes) and PullView (controls) adopt it in their own PRs.
- Test: `rotatingPullAsATransform`. Moves don't re-emit `levels`; the ease back emits only the turn; what is drawn is the same as with the turn carried in `levels`.

Frame cost on the GUI thread per pull move, offscreen at 3440×1440 device px and scale 1.25 on the Dell (`QSG_RENDER_LOOP=basic`; render times there are llvmpipe's, not a GPU's):

| Look | Before: avg / p95 / max | After |
|---|---|---|
| PlaceholderLook | 4.53 / 4.85 / 7.29 ms | 0.23 / 0.24 / 4.85 ms (the first move, which engages the pull) |
| Ember (ThemedLook, not yet adopting) | 7.50 / 8.74 / 12.53 ms | 7.64 / 8.77 / 9.65 ms (unchanged until themes adopts) |

Ember at 7.5 ms per move leaves under 1 ms of a 120 Hz frame. Most of that is ThemedLook's bindings, so Ember's own adoption is the fix. The ease back costs the same per frame as a move before this change, and only the turn after it. A zoom notch costs one frame of 18 to 40 ms (Shape tessellation at the new size), in both looks, and the aim highlight about 4 ms per aim change: noted for themes.

## Interface needs

- Additive on `PieController`: `ringTurnTransform`, `ringTurn`, `ringTurnLevel`, `ringTurnChanged()`; a look may declare `turnsRingByTransform`.
- tick-tock-controls' PullView: add `controller.ringTurn` when `ringTurnTransform` is on and `ringTurnLevel` is the pull's level (`level.rotation + (ringTurnTransform && ringTurnLevel == i ? ringTurn : 0)` holds in both modes). It must land before, or with, themes' adoption.
- tick-tock-themes' ThemedLook: declare `turnsRingByTransform` and turn its ring by `ringTurn`.
