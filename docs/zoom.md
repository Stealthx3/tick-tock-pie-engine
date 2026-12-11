<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Zoom and the remembered zoom

Every pie can be grown or shrunk while it is open (rule 1.15). Zoom changes only the size: slices keep their order, directions and actions, and hit targets still reach the screen edge. The layout engine applies it (`geometry.h`, `Metrics`), and the state machine holds the open pie's zoom (`PieStateMachine::zoomBy`, `setZoom`).

| | Value | Source |
|---|---|---|
| One notch | ×1.12 | looks spec, `effects.zoomStep` (approved 2026-11-30, edition 5.13) |
| Smallest, largest | 0.5, 3.0 | PLACEHOLDER (decision log, "Zoom": limits still open) |

Notches add up smoothly, and nothing snaps (motion studies). The limits are hard stops: a notch past them does nothing. Zoom needs no pointer: Ctrl with plus or minus, the controller triggers and a pinch reach the same `zoomBy` intent through the input layer (rule 1.15, device and input matrix).

## The remembered zoom: an accessibility setting

Maintainer decision, 2026-12-01 (`docs/decisions.md`): **each pie and The Timepiece remember their own zoom, per device.** It is an accessibility setting, not a cache. The rules that follow from this:

- **Written at once.** Every change is synced to disk immediately, so nothing is lost on a crash or a logout.
- **Never reset silently.** A stored value is rewritten only when the user changes it: by zooming, or through the settings page's set or reset. A value outside the limits is clamped when used, but stays in the file as written. A value that is not a number reads as the default and stays too. A version bump or a changed menu never touches it, because the key is the pie, not the menu's contents.
- **Live everywhere.** A change made in one process (by zooming, or on the settings page) reaches every host through KConfigWatcher. A pie that is open under that key resizes at once, and the next summon starts there. Summons also reread the file, so this holds even without a session D-Bus, and a notice that never arrives (`kwriteconfig6 --notify` exits before KConfig sends it, tick-tock-table#117) leaves nothing stale at the next summon (`aMissedNoticeIsReadAtTheNextSummon`, which covers the `[Pie]` speeds too). The file itself is watched too (audit LW-78): a `ticktockrc` copied in, synced from another machine or edited by hand applies live, also after an atomic replace.
- **Settable outside the gesture.** There is a per-key API and a documented file, for the shell's settings page (see "For the settings page").

### Where it is kept

The user's config folder (`$XDG_CONFIG_HOME`, usually `~/.config`), file `ticktockrc`, group `[Pie][Zoom]`, one entry per key. A key with no entry is at the default, 1 (the theme's size). "Per device" means per machine: the config folder belongs to one user on one machine.

```ini
[Pie][Zoom]
home=1.2544
window=0.8929
timepiece/clock=1.4
timepiece/home=1.12
```

The entries are declared in `src/renderer/ticktock-pie.kcfg` (KConfigXT, decided 2026-12-01: every repository declares its own group of `ticktockrc`). One `Double` entry per key in the table below, with default 1 and limits 0.5 and 3.0. The generated class is `PieSettings`, a `KCoreConfigSkeleton`; the `.kcfg` is installed to the KDE kcfg folder. `RememberedZoom` reads and writes the same entries, and also keeps keys not declared yet. Nothing moved, so no data migration was needed. A new key is added to the table and to the `.kcfg` in one pull request; a test checks that both list the same keys with the same limits.

### Keys

A key names one pie, or The Timepiece itself. It must stay the same between versions and between openings. Hosts pass it at summon (see "API"). Keys in use and reserved:

| Key | Element | Host |
|---|---|---|
| `home` | The home pie (Meta) | tick-tock-home-search |
| `table` | The Table's pie (the desktop) | tick-tock-table |
| `widget` | A widget's pie on the Table | tick-tock-table |
| `file`, `folder`, `image` | Context pies on a file, a folder, an image | tick-tock-context-pies |
| `context` | The dynamic context pie (any other context) | tick-tock-context-pies |
| `window` | The window pie, from the window overview or from a title bar (one element, one zoom) | tick-tock-windows, tick-tock-context-pies (title bar) |
| `notification` | The notification pie | tick-tock-notifications |
| `history` | The notification history pie, the recall button's fan (rule 6.7) | tick-tock-notifications |
| `recall` | The notification recall list | tick-tock-notifications |
| `status` | The status pie | tick-tock-timepiece |
| `timepiece/clock` | The Timepiece's own size (not a pie: read and written with `zoomFor` and `setZoomFor`) | tick-tock-timepiece |
| `timepiece/home`, `timepiece/status`, `timepiece/tray`, `timepiece/app` | The fans opened from The Timepiece | tick-tock-timepiece |

A new element picks a short lowercase key, with `component/element` when one component owns several. It adds the key here through a pull request, since the key list is part of this shared interface.

**A pie that passes no key** uses the controller's `zoomKey`. When that is empty too, it uses its menu root's `id` (every menu has one: `docs/menu-model.md`). That is stable only when the root id is. A host whose root ids change between openings (for example `file:<path>`) must pass a key, or every opening gets a new entry that starts at the default.

## API (QML module `org.ticktock.pieengine`)

**`RememberedZoom`** is a singleton: one instance per process, shared by every QML engine and every `PieController`.

| Member | |
|---|---|
| `zoomFor(key)` | The zoom for `key`, clamped; `defaultZoom` when none is stored, and for an empty key. |
| `setZoomFor(key, zoom)` | Stores `zoom`, clamped, and writes it at once. Ignored for an empty key or a value that is not a number. |
| `zoomBy(key, notches)` | Grows (positive) or shrinks `key`'s zoom by notches. |
| `isSet(key)` | Whether `key` has a stored zoom. |
| `reset(key)`, `resetAll()` | Back to the default: removes the entry, or every entry. |
| `reload()` | Rereads the file (summons do this themselves). |
| `keys` (`list<string>`) | Every key with a stored zoom, sorted. |
| `declaredKeys` (`list<string>`) | Every key declared in `ticktock-pie.kcfg`, in its order: the elements a settings page lists, set or not. |
| `minimum`, `maximum`, `step`, `defaultZoom` | 0.5, 3.0, 1.12 and 1. |
| `revision` (`int`) | Grows on every change. Bind with `RememberedZoom.revision, RememberedZoom.zoomFor("timepiece/clock")` so the binding updates. |
| `zoomChanged(key)`, `changed()` | One key changed, here or in another process (resets included), or anything changed. |

**`PieController`:**

- `zoomKey` (`string`): this controller's pie. A summon call's own key wins over it, and the menu root's id is the last fallback.
- `activeZoomKey` (`string`, read only): the key the open pie uses (empty when closed).
- `rememberZoom` (`bool`, default `true`): summons start at the key's zoom, `zoomBy()` saves the new size under it at once, and a change made elsewhere resizes the open pie live. When it is `false`, a summon starts at 1 (or keeps the open pie's size when it replaces an open pie), and nothing is read or saved. Use `false` for previews and tests.
- Every summon call takes a last, optional `zoomKey`:
  - `summonJson(json, x, y, mode, isHome, buttonHeld = false, zoomKey = "")`
  - `summonFanJson(json, x, y, form, spanStart, hubless, deadRadius, mode, isHome, buttonHeld = false, zoomKey = "", anchorRadius = -1, slicesUnderAnchor = true, hostRect = Qt.rect(0, 0, 0, 0), form = "")` (`anchorRadius` is in px and not scaled by the pie zoom: the clock keeps its own size; `hostRect`, in screen px, is the host's whole widget, which a submenu opened as a pie keeps its rim and overhang clear of, audit LW-70)
  - `summonRingJson(json, x, y, width, height, plate, mode, isHome, buttonHeld = false, zoomKey = "")`
  - C++: `summon(menu, at, mode, isHome, buttonHeld = false, zoomKey = {})` and `summonAnchored(menu, apex, anchor, mode, isHome, buttonHeld = false, zoomKey = {})`

The core (`TickTock::PieEngineCore`) stays free of KDE Frameworks. It takes the zoom as a summon argument and as `setZoom`. The renderer keeps the remembered values with KConfig (KF6 Config).

## For the settings page

This is an input for the shell's settings ("Pie size (zoom)", shell settings list). The page can do all of the following through `RememberedZoom`, or with KConfig directly on `ticktockrc [Pie][Zoom]` with `KConfig::Notify`:

- list each element: `declaredKeys` (the `.kcfg`'s keys, the table above), plus `keys` for anything else stored;
- show each element's zoom (`zoomFor`), and whether it differs from the theme's size (`isSet`);
- set one element (`setZoomFor`, within `minimum` to `maximum`, in steps of `step` if it uses a detent dial, rule 2.11);
- reset one element (`reset`) and reset all (`resetAll`).

Open pies and The Timepiece follow the page's changes live.

## Limits and accessibility

The limits stay 0.5 to 3.0, and I propose no change. Sizes are logical pixels, so Plasma's display scale and text scaling multiply on top of the zoom. At 3.0 a full pie's rim is 900 logical pixels across, close to the height of a 1080p screen at 100% scale. Below 0.5 the hub is 24 px, smaller than a comfortable target. What a grown pie does at a screen edge is still open (decision log, "Zoom").

## Tests

`tick-tock-pie-engine.renderer.rememberedzoom` runs through the built QML module in `QStandardPaths` test mode, so it never touches a real `ticktockrc`. It runs under `dbus-run-session` where that exists. It checks:

- each pie keeps its own zoom and writes it at once;
- the key fallbacks (summon argument, `zoomKey`, root id);
- set, reset one and reset all, with an open pie following live;
- values outside the limits or not numbers are never rewritten;
- clamping;
- `rememberZoom: false`;
- a change written by another process arrives and resizes an open pie, and a QML binding on `revision` follows it.

`core.statemachine` checks `setZoom`.
