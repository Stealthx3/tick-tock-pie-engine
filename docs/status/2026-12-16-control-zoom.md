<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# A control has its own zoom (2026-12-16, branch control-zoom)

The maintainer, on round 30: "Zoom values for controls should only affect the control that's been zoomed, not the pie." And: "A-Z reel zoom is still incredibly laggy".

- **The rule** (`docs/zoom.md`, "Controls have their own zoom"): zooming while a reel, dial, detent dial, colour wheel or hub pad is open changes that control only. Back, the pie is exactly as it was. Each control is remembered by what it is (`control/a-z-reel`, `control/output-volume`), the same wherever it is opened from; one never zoomed takes its pie's zoom, which is not stored.
- **The interface**, all additive on `PieController`: `separateControlZoom` (off by default: everything as before), `controlZoom`, `controlCenter`, `controlHubRadius`, `controlRadius`, `controlZoomKey`, and one notice for them, `controlGeometryChanged()`. `zoom`, `levels` and the control's own entry in `levels` stay the pie's.
- **Written once per gesture:** a zoom made with notches is on disk 250 ms after the last one (PLACEHOLDER) or when the program quits, for pies and The Timepiece too. How a pie's zoom looks and feels is unchanged. This bends "persisted at once" (2026-12-01); `docs/decisions.md` says so.

What one notch on an open reel costs the GUI thread in the engine and its readers, on the Dell (Qt 6.11, median of 160; drawing is not in it):

| | main, 240 items | now, 240 items | main, 24 items | now, 24 items |
|---|---|---|---|---|
| The engine alone, nothing reads | 0.05 ms | 0.003 ms | 0.01 ms | 0.003 ms |
| ControlHost reads it too | 10.2 ms | 0.004 ms | 1.3 ms | 0.004 ms |
| A look copies `levels` once | 11.3 ms | 0.004 ms | 1.5 ms | 0.004 ms |
| A look copies them three times | 11.7 ms | 0.004 ms | 1.7 ms | 0.004 ms |
| The zoom remembered, as in a host | **18.5 ms** (p95 23.4) | **0.009 ms** (p95 0.025) | 8.0 ms | 0.010 ms |

Most of it was building `levels` (about 10 ms for 240 items), then the write to `ticktockrc` (about 7 ms). Both are the engine's. Opening a reel still builds `levels` once. The one write after a gesture still costs its 7 ms, when nothing moves any more.

Tests: statemachine `controlsHaveTheirOwnZoom` (six kinds of control, from a whole pie, edge and corner fans and an anchored fan, three pie zooms), `controlZoomStartsLimitsAndOldHosts`, `aReelUnderASubmenuAndNearAnEdge`; rememberedzoom `aGestureIsWrittenOnce`, `controlsRememberTheirOwn`, `aControlsZoomLeavesTheLevelsAlone` (240 items, and a host that knows only `zoom`).

## Interface needs

- **tick-tock-controls:** `ControlHost` sets `separateControlZoom` and takes the control's place and size from the four properties, on `controlGeometryChanged()` without reading `levels`. Until then nothing changes, the lag included (but for the writes).
- **tick-tock-themes:** what ThemedLook draws round a control follows `controlCenter`, `controlRadius` and `controlZoom`. Before controls' change or together with it, not after: the properties are right in both modes, but once controls zooms on its own, a ring that still follows `levels` stays at the pie's size while the control grows.
- **Settings page:** six new keys in `ticktock-pie.kcfg`, listed by `RememberedZoom.declaredKeys`; they need names where the page lists elements.
