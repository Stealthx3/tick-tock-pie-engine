<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# 2026-12-20: room for a pull's notch 150 px out (branch feat/pull-later-snap)

The maintainer: "The destruct slice snap needs to happen later". tick-tock-controls moves its notch from 110 to 150 px past the rim at zoom 1. The engine keeps no room for it (2026-12-16) and its code does not change; only the tests and comments that name the distance do.

The least room past the rim, toward the farthest screen corner, for every pie, edge fan, corner fan and hollow ring (121 places on each screen; the notch grows with the zoom, so this is in px at zoom 1):

| Zoom | 1280x800 | 1366x768 | 1920x1080 | 2752x1152 |
|---|---|---|---|---|
| 1 | 359 | 388 | 705 | 1096 |
| 1.25 | 208 | 231 | 485 | 797 |
| 2 | 227 | 242 | 401 | 596 |
| 2.5 | 152 | 163 | 291 | 447 |
| 3 | **102** | **111** | 217 | 347 |

So the whole notch fits up to zoom 2.5 everywhere. At zoom 3 on the two small screens it does not in the worst places: there tick-tock-controls brings it in to the farthest corner, 100 and 109 px at zoom 1 (300 and 327 on screen), well above its least of 48. Child rings at a high zoom are brought in the same way, sooner than at 110 px (tick-tock-controls' status of 2026-12-16 has that table).

## Tests

`core.geometry` `pullNotchReachableInOneDirection`: 150 px up to zoom 2.5, the least (48) at 3, and 1280x800 added. `core.statemachine`: the two tests that name the distance. The core tests pass on Ubuntu 26.04 in the local container.

## Interface needs

None, and no order: tests and comments only.
