# tick-tock-pie-engine

Pie engine for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 1.

Part of the Tick-Tock release 1 candidate: install the [.deb from tick-tock-shell](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212).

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

## Release 1 candidate, as it runs today

The engine's pies drawn with the Ember theme from the release 1 candidate (rendered headless at 1366 × 768). The [`.deb` for Ubuntu 26.04](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212) is on tick-tock-shell's releases page.

<table>
<tr>
<td width="50%"><img src="docs/readme/shot-node-chain.png" alt="A node chain: the Home pie shrunk to a small node below, and its Apps submenu open above it as a full pie with Mail aimed."></td>
<td width="50%"><img src="docs/readme/shot-edge-fan.png" alt="The same Home pie summoned at the bottom edge, opened as a half-circle edge fan with Files aimed."></td>
</tr>
<tr>
<td><sub><b>A node chain.</b> Apps opened from the Home pie, which shrinks to a node; the aimed slice's name is in the hub.</sub></td>
<td><sub><b>The edge fan.</b> Summoned at the bottom edge, the pie opens as a half circle and keeps its slice order.</sub></td>
</tr>
</table>

## Roadmap

Tick-Tock grows one form factor at a time, on the same pie engine. Every release keeps the earlier ones working.

| Release | What it adds | First hardware |
|---|---|---|
| **Release 1** (release candidate now) | The desktop and laptop shell on KDE Plasma 6 (Wayland): the home pie and search, controls inside the pie, context pies, the Timepiece, notifications, the window overview, the Table and widgets, and themes. Mouse, touchpad, keyboard, pen and touch screen. Shipped as a `.deb` for Ubuntu 26.04. | A Linux desktop and a 2016 laptop as the low-end floor |
| **Release 1.5** | Gestures and game controllers on the desktop: shared hold timings, a gesture vocabulary in the input layer, and SDL3 controllers working alongside KWin. | The same machines, plus a desktop controller |
| **Release 2** | PC handhelds: a 10-foot-friendly layout driven by the controls and the touch screen. | Steam Deck |
| **Release 3** | The living room: TV and remote, with a game mode. | A home theater PC |
| **Release 4** | Tablets. | A Linux tablet |
| **Later** | Phones, watches and XR, on thin hosts around the same portable core. | |

Alongside the releases, **Tick-Tock OS** is planned: an Ubuntu 26.04 LTS based distribution with Tick-Tock as its default session, starting after the first package release.

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
