<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Qt 6.8: the look snapped to NaN (2026-12-13, branch qt68-renderer-tests)

Pins round 28 (shell#111) failed only on Debian 13 (Plasma 6.3, Qt 6.8.2), in six renderer tests: rotatingPullTurnsTheRingNotTheHub, hublessFanShowsThePlate, hollowRingWithPlate, placeholderLookDetails, cornerHubTextStaysVisible, and fractional-scale-1.5's hub centre.

- **One cause:** #117's device-pixel snap in PlaceholderLook read `Window.window.devicePixelRatio`. Qt 6.8 has no QML property for it: `QWindow::devicePixelRatio()` is a plain function there, so it read as undefined, `dpr` was 0, and every `snap()` gave NaN. Icons, the hub, plates and node labels were placed nowhere. Newer Qt exposes the property, which is why Ubuntu, Arch and the Dell passed.
- **Fix:** the window's ratio where Qt exposes it, else the attached `Screen.devicePixelRatio` (every Qt 6), else 1. No test was loosened or skipped.
- **Guard:** the fractional-scale test now checks that the look's `dpr` equals the window's. On Qt 6.8 with the old code it read 0 against 1.25.
- **Checked:** in the Debian 13 image (`localhost/ticktock-dev:debian-plasma`, Qt 6.8.2), 15/15 tests pass; the six failed before. On the Dell (Ubuntu, Qt 6.11), see the PR.

Interface needs: none.
