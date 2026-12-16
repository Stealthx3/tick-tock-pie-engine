<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Nothing keeps room for a pull any more (2026-12-16, branch pull-reach-120)

The maintainer: "The destructive pull field seems a bit shallow." tick-tock-controls raises its notch from 72 to 110 px at zoom 1. Giving `Metrics::pullReach` that room would have pushed hollow rings even further off what they surround. Since the rotating pull (#104) the ring turns the pulled slice toward the pointer, so a notch needs room in one direction, not all round. Ordinary pies and fans have kept none since then; now hollow rings, child-ring arcs and the submenus of anchored pies keep none either (agreed with the integration session). **`Metrics::pullReach` and `layoutLevel()`'s `pullReach` are removed**; no other repository used them.

Measured on the core's own layout, on 1366×768, 1920×1080 and 2752×1152, zooms 0.5 to 3:

- **A hollow ring stays nearer its content** (files, folders, games, selected text). For a 96 px icon at the desktop's top left (70, 70), the same on all three screens:

| Zoom | Shift before | Shift now | Directions with room for the notch |
|---|---|---|---|
| 0.8 | 180 px | 94 px | 48 % |
| 1 | 250 px | 143 px | 48 % |
| 1.25 | 338 px | 203 px | 48 % |
| 2 | 600 px | 385 px | 48 % (29 % on 1366×768) |
| 3 | 949 px | 626 px | 24 % on 1920×1080, 29 % on 2752×1152, 17 % on 1366×768 |

- **The notch (110 px) is reachable in at least one direction for every pie, edge fan, corner fan and hollow ring**, at every zoom on all three screens. Tightest: an ordinary pie in the middle of 1366×768 at zoom 3, with 6 px to spare. No fan is without one.
- **Child rings are the exception, at high zoom, and were before:** their centre is the pie's, so keeping room never moved it, and from some zoom on the ring is larger than the screen. The notch fits everywhere up to zoom 2 (the first ring) and 1.5 (the second) on 1366×768, 2.8 and 2.1 on 1920×1080, 3 and 2.9 on 2752×1152.
- **A ring is whole on screen wherever it was, and in more places.** At zoom 3 on 1920×1080 its rim is no longer cut off (111 px before), nor on 2752×1152 (39 px before). On 1366×768 the ring with what is drawn past it is larger than the screen from zoom 2.25: at zoom 3 the rim alone is 900 px across, and 195 px of it are cut off (423 before).
- Ordinary pies and fans do not move.

Tests: `pullNotchReachableInOneDirection` (pies, fans, rings round 24, 96 and 200 px content, child rings up to zoom 1.5; three screens), `hollowRingStaysByItsContent` (new), and the child-ring and anchored-submenu tests now ask that a pull slice changes no placement.

## Interface needs

tick-tock-controls: `PullModel` can bring its notch inward, but `ControlHost` passes it no reach, so a pull toward a near edge cannot reach the notch and the pointer turns elsewhere. Only a child ring at high zoom has no direction left; passing the reach there would fix it.
