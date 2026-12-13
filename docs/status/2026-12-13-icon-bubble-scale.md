<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The icon bubble: a more liberal bar, at the environment's perceived size (2026-12-13, branch icon-bubble-scale)

The maintainer, at scale 1.25: "The per-slice icon bubble accessibility feature needs a more liberal range for when it starts to get used, and needs to account for the DPI scaling set for the current enviornment."

- **More liberal:** `PieController.minIconSize` defaults to 24 logical px (PLACEHOLDER; it was 16). A look may set its own bar, its normal icon size say, by declaring `property real minIconSize` (PieView passes it).
- **The environment's scaling:** a new `PieController.perceivedScale` is the application font's configured size (its pixel size, or its point size at the screen's logical DPI, where a forced font DPI reaches Qt; not the matched font, which a system without fonts does not size) over 10 pt at 96 DPI (13.33 px), never below 1 and at most 3. A bigger font or a forced font DPI raises it, a font change while running is followed, and a host may set or reset it. The bubble's bar, its icon (`previewSize`, 28 × scale), and its margin and gap (`previewMargin`, 6 × scale) all follow it.
- **The display's scale** (devicePixelRatio, 1.25 on DP-2) needs no factor of its own: all of this is in logical px, which that scale already makes the same perceived size. A test shows the bubble is the same at DPR 1, 1.25, 1.5 and 1.75.
- Tests: renderer `bubbleFollowsThePerceivedSize` (an edge fan's 35 px icon: no bubble at 13 px text, a bubble at 20 px text, scale 1.5, with a 42 px icon and 9 px margin; override and reset). `fractional-scale-{1,1.25,1.5,1.75}` `bubbleIsTheSameAtEveryScale`: a corner fan's about 19 px icons, above the old 16 px bar, now get the bubble at every scale; an edge fan's do not. `previewSizesAreOnScreen` uses the new bar.

- Without a GUI application (a plain QCoreApplication, such as the remembered-zoom test) the scale is 1: there are no fonts to measure (`qobject_cast`, since `qGuiApp` is set under any application).

Interface needs: additive on `PieController` (`perceivedScale`, `previewMargin`; `minIconSize`'s default and meaning, `docs/looks.md`). tick-tock-themes' ThemedLook: take its pill's margin from `previewMargin` and may declare its `minIconSize`.
