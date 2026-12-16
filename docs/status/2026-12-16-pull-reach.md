<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Room for a deeper destructive pull (2026-12-16, branch pull-reach-120)

The maintainer: "The destructive pull field seems a bit shallow." tick-tock-controls raises its notch from 72 to 110 px at zoom 1. `Metrics::pullReach` follows, from 97 to 120 (110, plus 10 so the pointer can pass the notch; PLACEHOLDER). Pin the two together.

Measured on the core's own layout, at zooms 0.8, 1, 1.25 and 3, on 1920×1080 and 2752×1152, and 1366×768 where noted.

- **Ordinary pies and fans do not move** (a window's title bar, the desktop, Close at the top of a window): 250,284 placements compared, none differ. They have not used `pullReach` since the rotating pull (#104).
- **The notch still fits in at least one direction everywhere.** At maximum zoom on 1366×768, a pie in the middle has 4 px to spare past the notch, so not all of the 10. Fewer directions have room than before: a pie 200 px down at zoom 1 goes from 86 to 78 % of them, one in the middle at zoom 3 on 1920×1080 from 61 to 48 %.
- **Hollow rings move further** (files, folders, games, selected text). They were already far off: for a 96 px icon at the top left of the desktop (70, 70):

| Zoom | Shift with the rim only (21) | Before (97) | Now (120) |
|---|---|---|---|
| 0.8 | 94 px | 180 px | 206 px |
| 1 | 143 px | 250 px | 283 px |
| 1.25 | 203 px | 338 px | 378 px |
| 3 | 626 px | 949 px | 1047 px |

  At zoom 1 the ring no longer goes round its icon in 42 % of places before and 48 % now on 1920×1080 (22 % with the rim only). At zoom 3 its rim is cut off by the bottom edge, 111 px before and 180 px now on 1920×1080 (nothing with the rim only).
- **Child-ring arcs** turn away from their slice a little more often (zoom 1, 1920×1080: at 48 % of places before, 55 % now).
- **Submenus of anchored pies** would open further away, but no host has a pull slice in one today. On 1366×768 above zoom 1.3 the pull's room no longer fits beside a band along the screen's long edge (1.42 before); what is drawn stays clear of it.
- Tests: `pullNotchReachableInOneDirection` gains 2752×1152 and zooms 0.8, 1.25 and 2.9, and names the one exception. `anchoredPieSubmenuClearsTheHostRect` always asks what is drawn to clear the host, and the pull's room wherever the screen holds both.

## Open: rings should stop keeping the pull's room

Proposed to integration, not built: let hollow rings, arcs and anchored submenus keep only the rim's overhang, as ordinary pies have since #104. The ring turns the pulled slice toward the pointer there too. It would bring the shift below what it was before this change, and at least 48 % of directions keep room for the notch up to zoom 1.25 (7 % at zoom 3 on 1366×768).

## Interface needs

tick-tock-controls does not bring its notch inward near an edge today: `ControlHost` passes no reach to `PullModel`, so a pull toward a near edge cannot reach the notch and the pointer has to turn elsewhere. With a deeper notch that happens in more directions.
