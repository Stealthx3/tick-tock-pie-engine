<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Zoom and the remembered zoom

Every pie can be grown or shrunk while it is open (rule 1.15). Zoom changes only the size: slices keep their order, directions and actions, and hit targets still run to the screen edge. The layout engine applies it (`geometry.h`, `Metrics`); the state machine holds the open pie's zoom (`PieStateMachine::zoomBy`).

| | Value | Source |
|---|---|---|
| One notch | ×1.12 | motion studies, "Pie zoom" (GUESS) |
| Smallest, largest | 0.5, 3.0 | PLACEHOLDER (decision log, "Zoom": limits open) |

Notches add up smoothly, and nothing snaps (motion studies). The limits are hard stops: a notch past them does nothing.

## Remembered zoom: one per device

The maintainer decided on 2026-12-01: **"Remember everywhere"**. This answers the decision log's open point "Zoom: whether a pie remembers its zoom per device, per app or not at all". Every pie and The Timepiece share **one** remembered zoom on a device. If a pie is grown anywhere, the next pie opens at that size: the home pie, a context pie, a fan from The Timepiece, a hollow ring.

- **Where it is kept:** the user's config folder (`$XDG_CONFIG_HOME`, usually `~/.config`), file `ticktockrc`, group `[Pie]`, key `Zoom` (a number, 1 when absent). The file is meant for shell-wide Tick-Tock settings that every host reads. "Per device" means per machine: the config folder is per user and per machine.
  ```ini
  [Pie]
  Zoom=1.2544
  ```
- **Who writes it:** `PieController.zoomBy()` while a pie is open, and anyone who sets `RememberedZoom.zoom` (for example The Timepiece, or the settings app's "Pie size (zoom)", shell settings list). Writes are delayed until 250 ms after the last change, so a burst of wheel notches is one write. They are flushed when the host exits.
- **Other processes:** every write is made with `KConfig::Notify`, and each host watches the file with `KConfigWatcher`. A change made in one host (the home pie's process) reaches the others (The Timepiece, context pies) without a restart. A pie that is already open keeps its size; the next summon uses the new value. KConfigWatcher needs the session D-Bus. Without it, a host still reads the file at start and on its own changes.

## API (QML module `org.ticktock.pieengine`)

**`RememberedZoom`**, a singleton. One instance per process, shared by every QML engine and every `PieController`:

| Member | |
|---|---|
| `zoom` (`real`, read/write) | The remembered zoom, clamped to the limits. Setting it saves it. |
| `minimum`, `maximum`, `step` (`real`, constant) | 0.5, 3.0, 1.12 |
| `zoomBy(int notches)` | Grows (positive) or shrinks the remembered zoom without a pie open. |
| `flush()` | Writes a pending change now. |
| `zoomChanged()` | Changed here or in another process. |

**`PieController`:**

- `rememberZoom` (`bool`, default `true`): summons start at `RememberedZoom.zoom`, and `zoomBy()` saves the new size there. When it is `false`, a summon starts at 1 (or keeps the open pie's size when a summon replaces an open pie), and nothing is saved. Use `false` for previews and tests.
- Every summon call takes a last, optional `zoom`. A value of 0 or less (the default) means the remembered zoom; any other value opens the pie at that size, clamped to the limits. A pie opened at an explicit size still saves its zoom when `zoomBy()` grows or shrinks it.
  - `summonJson(json, x, y, mode, isHome, buttonHeld = false, zoom = 0)`
  - `summonFanJson(json, x, y, form, spanStart, hubless, deadRadius, mode, isHome, buttonHeld = false, zoom = 0)`
  - `summonRingJson(json, x, y, width, height, plate, mode, isHome, buttonHeld = false, zoom = 0)`
  - C++: `summon(menu, at, mode, isHome, buttonHeld = false, zoom = 0)` and `summonAnchored(menu, apex, anchor, mode, isHome, buttonHeld = false, zoom = 0)`

The Timepiece needs no extra call: its fans open at the remembered zoom. It reads or sets `RememberedZoom.zoom` for its own size, if that should follow.

The core (`TickTock::PieEngineCore`) stays free of KDE Frameworks. It takes the zoom as a summon argument. The renderer keeps the remembered value, with KConfig.

## Tests

`tick-tock-pie-engine.renderer.rememberedzoom` runs through the built QML module with `QStandardPaths` test mode, so it never touches a real `ticktockrc`. It runs under `dbus-run-session` when that exists, so the cross-process path through KConfigWatcher is tested too. It checks these points:

- zoomBy in one pie is where the next summon of that pie and of another pie starts, and it is saved;
- a burst of notches is one write;
- an explicit zoom on `summonFanJson` and `summonRingJson`;
- clamping;
- `rememberZoom: false`;
- the QML singleton is the controllers' instance;
- a change written by another `KConfig` arrives through the watcher.
