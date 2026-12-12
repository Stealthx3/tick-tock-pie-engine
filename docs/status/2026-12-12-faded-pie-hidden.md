<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# A faded pie is hidden from screen readers (2026-12-12, branch faded-pie-hidden)

Found by home-search's Phase 7 pass: under the search overlay, the home pie faded to opacity 0 still read as showing on AT-SPI, so a screen reader could land on slices nobody can see. Qt's accessibility reads only an item's own opacity. `PieView` now holds its look in a stage that is not visible while the view's opacity is 0. The look keeps running its motions (no theme uses render-thread animators), and nothing changes for hosts.

- Tests: renderer `aFadedPieIsNotVisibleToScreenReaders`; the AT-SPI e2e gains a fourth pass, `atspi_app faded` walked with `--faded`.
- Interface needs: none. `lookItem` is now a child of that stage rather than of the view; its size still follows the view.
