# tick-tock-pie-engine

Pie engine for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 1.

The menu and context model with its versioned data format, the layout engine (node chains, child rings, the edge fan, zoom), the pie's state machine, and the QML renderer with the default look.

**Owns:** The menu model and its data format (shared interface).

| | |
|---|---|
| Depends on | None. |
| Builds on | Qt Quick, the Qt Quick Shapes curve renderer, Qt SCXML or a hand-written state machine, layer-shell-qt for the pie surface. |
| First prototype | A pie that opens at the cursor on Meta in a nested `kwin_wayland` session, in both modes, with the edge fan and zoom (first half of the roadmap's first test, M1). |
| Done when | Every slice can be hit anywhere in its sector out to the screen edge; the same path gives the same result as a node chain and as child rings at every zoom (by the two activations of the pie navigation rule, 2026-12-01: movement alone never selects); the state machine tables for Back, hub-to-home and dismissing pass. |
| Check first | The pointer position at the moment Meta is pressed, before the pie surface exists. |
| Design sources | Artbook rules 1.2 to 1.6, 1.9, 1.12, 1.15, 2.21, 2.23 (pp. 12 to 24); case study pp. 25 to 29; motion studies (desktop: aim, select, cancel, swap, chain, edge, zoom, targets). |

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
