# The menu model and its data format

**Shared interface, owned by tick-tock-pie-engine.** Every component that builds a pie (home, context pies, the Timepiece, windows, the Table) hands the engine a menu in this model. A change to it is opened here as a pull request and reviewed by tick-tock-shell, the integration project, before it merges (CLAUDE.md, "Shared interfaces"). The format carries a version number from its first release (plan section 4; case study p. 10, the lesson of Kando's schema migrations).

Format version: **2** (milestone M3: controls are slices). Version 1 documents are still read. Code: `src/core/menu.h` (the model), `src/core/menuformat.h` (reading and writing).

## What a menu is

A menu is a tree of items. The root names what the pie was summoned on: the hub shows its label at rest (rule 1.3). The root's items are the first level of slices, **clockwise from the top**: item 0 points to 12 o'clock and the rest follow clockwise, evenly spaced. An item with items of its own is a submenu; one without is a leaf, and choosing a leaf reports it to the host with its action.

The model holds no geometry and no look: where slices point on screen, edge fans and zoom are the layout engine's job (`geometry.h`; the zoom a pie opens at is remembered per pie and per device under a key the host passes, with the root's `id` as the fallback: `docs/zoom.md`), and the look is the theme's (rules 1.17 to 1.19).

| Field | Type | Required | Meaning |
|---|---|---|---|
| `id` | string | yes | Stable among its siblings. Slices keep their place by id (rule 2.31), so an id must not change between two openings of the same menu. Unique among siblings. |
| `label` | string | yes | The item's name. The hub shows it while the slice is aimed (rule 1.3). |
| `icon` | string | no | A freedesktop icon name. Slices use icons where one fits (rule 1.13); without one, the label is the fallback (rule 1.14). |
| `description` | string | no | The hub's line of metadata while aimed (rule 1.3). On the root: the metadata at rest. |
| `shortcut` | string | no | A key combination that quick-selects the slice while its pie, or one it is in, is open: the open level's slices first, then what is further in, the nearest level first and slices in order (rules 1.11, 2.34; since 2026-12-18). It runs the action without opening what is on the way; what has to be pulled is only aimed, or the slice it is in. The hub shows it while the slice is aimed. Written as Qt writes it (`Ctrl+X`, `Alt+F`, `Meta+1`). Opened from the keyboard, each slice shows its combination (rule 2.35). Which modifier carries what is an open point in the matrix. |
| `enabled` | boolean | no, default `true` | `false`: the item stays in its slot, dimmed, and cannot be chosen (rules 2.28 and 2.30). Never leave an item out to disable it: that would move the slices after it and break learned strokes. |
| `action` | object | leaves only | What the host runs: `type` (string), `args` (object of strings) and `stays` (boolean, default `false`: "An action that stays" below). The engine never runs actions. Types are defined by the component that builds the menu, for example `window.activate` with `args.window`. A submenu cannot have an action. |
| `control` | object | no (version 2) | The slice is a control (rules 2.7 to 2.16): see "Controls" below. |
| `checked` | boolean | no (version 2), default `false` | A flip slice: the switch is on (rules 2.12, 2.20, 2.26). A plain slice (no `control`): the current choice of a radio group, such as the Timepiece status pie's current output (LW-38). Looks draw it as a flip slice's on state; choosing it runs its action as usual, and the host moves the mark with `setChecked`. Not on other controls or gaps. |
| `accessibleDescription` | string | no (version 2) | What a screen reader says in place of `description` where the drawn text does not read well, such as "…" for a value not known yet. Empty: say nothing. Absent: say `description`. Looks use it for the slice's accessible description and in the aim announcement (`docs/accessibility.md`). Asked for by The Timepiece. |
| `busy` | boolean | no (version 2), default `false` | Still loading, such as a scan not in yet (the Timepiece's Wi-Fi list, decision 46). The item keeps its slot, shows a spinner instead of its icon, is dimmed, takes no aim and cannot be chosen. It needs no action: a placeholder such as "Searching…" is a busy item. |
| `gap` | boolean | no (version 2), default `false` | An empty slot: the slice keeps its place and its direction, so every other slice keeps its own (rule 2.30), but nothing is drawn there, it takes no aim, is never chosen and is not exposed to screen readers. `{"gap": true}` needs no `id` or `label` (an `id`, if given, is still unique among its siblings) and may carry no `action`, `items`, `control`, `shortcut` or `checked`. The root is never a gap. For pie layouts edited in System Settings (tick-tock-themes, `docs/pie-layouts.md`, entry `empty`). |
| `badge` | string, at most 4 characters | no (version 2) | A short mark on the slice, such as how many unread notifications an app has (plate nt-history: "5", "99+"). Looks draw it as a small badge on the slice's rim and say it after the slice's description. A gap has none. |
| `layouts` | object | no (version 2), submenus and the root | This level's slot order in the fan forms: `fan` (an edge fan) and `corner` (a corner fan), each an array of entries, `"item:<id>"` (a child by its `id`) or `"empty"` (a slot that stays empty), listed along the fan's sweep from its counter-clockwise end (a bottom-edge fan: left to right, 9 o'clock to 3 o'clock). See "Layouts per form" below. |
| `kind` | string | no (version 2) | What the item stands for, where looks treat it differently. `"app"`: an application (an app slice, a favourite, a tray app, an app-icon pie's app): while it is aimed, on a slice or on a reel, the hub previews its `icon` above its name (rule 1.3). Absent or empty: an ordinary item. Other values are kept with a warning and mean nothing yet. |
| `appId` | string | no (version 2) | The app the item starts or stands for, as its desktop file id (`org.kde.kate`; `.desktop` optional), where the owner knows it: an app slice, an app-icon pie's root and its Open, a context menu's "Open with Kate" or "Configure Printers…" that starts an app. Looks use it to find the theme's own icon for that app (tick-tock-themes, `docs/app-icons.md`), which `icon` alone cannot do when the app borrows a name other things use (`printer`) or has none. The owner still puts the icon to draw in `icon` (the app's `Icon=`). A look may draw the theme's icon for the app in place of `icon`, so give `appId` only where the slice should show the app's icon: not on one of the app's own actions ("New private window") that has an icon of its own. Absent or empty: not known, or not an app. Independent of `kind`. |
| `separator` | boolean | no (version 2), default `false` | A separator comes before this item, where the app's menu has one (rules 2.25, 2.42). In a list it is a short row of ticks of its own between this row and the one before, which aims nothing (`Metrics::listSeparatorHeight`, 13, plate p. 60). Ignored on a level's first item. |
| `section` | string | no (version 2) | This item starts a named section, such as "View" (rule 2.25): a separator before it that carries the name. Implies `separator`. |
| `radio` | boolean | no (version 2), default `false` | One option of a radio group shown as an item of its own, as the themed list keeps the app's own items (rule 2.42: radio dots). Looks draw a radio dot, filled when `checked` (the current choice). A plain slice: no control. |
| `items` | array of items | no | Present and not empty: the item is a submenu. |

### Controls

A control slice changes a value inside the pie instead of running an action and closing (rule 2.7; case study p. 40, "The control model"). The menu names the control's **type** and its **binding**; tick-tock-controls owns how each type looks, which inputs turn it and the haptic ticks, and it reads and writes the bound value. The engine never touches the value.

| Field | Type | Meaning |
|---|---|---|
| `type` | string | `dial`, `detent-dial`, `flip`, `color-wheel`, `pull`, `reel`, `hub-pad`, `music` or `calendar`. Any other name: "A type this engine doesn't know" below. |
| `binding` | string | What the control is bound to, for example `output-volume`, `screen-brightness` or `output-mute` (the built-in bindings are listed in tick-tock-controls' README). Required for `dial`, `detent-dial`, `color-wheel` and `hub-pad`; optional for `flip`, where the host may handle the switch itself, and for `music`, which follows whatever is playing. |
| `args` | object of strings | Settings for the binding, such as which player or which display. |

How the engine treats each type:

- **`dial`, `detent-dial`, `color-wheel`, `hub-pad`, `music`, `calendar`**: choosing the slice (a click, a stroke that ends on it, Enter or its shortcut) opens the control **in the pie's place**, as a pie of its own (form `Control`): it adds no node to a chain, every held press is reset, and the control runs its own input until a selection or Back. Back restores the pie, aimed at the control's slice. A crossing stroke never opens one. No items and no action.
- **`reel`**: its items open as an A to Z reel in the pie's place (form `Reel`, rule 2.15). Every submenu of **more than eight** items opens the same way without declaring it (rule 2.21), down to the third level; below it a list (rule 2.23). Choosing a submenu on a reel opens it in the reel's place; Back returns to the reel.
- **`flip`**: the slice is a switch that shows `checked`. A click, Enter or its shortcut flips it and the pie stays open; a stroke that ends on it flips it and closes the pie (rule 2.26). The engine reports every flip to the host (`toggled`), and the host reports outside changes back (`setChecked`). No items; an action is optional and is passed along with the flip.
- **`pull`**: needs the action it confirms, and no items. The slice is pulled past the rim to a notch (rule 2.14): tick-tock-controls' `ControlHost` follows the pull and, when it is let go at the notch, calls `confirmPull`, which runs the action and closes the pie. A click, a stroke that ends on it, Enter or its shortcut only aims it (case study p. 27, interpretation). Without a control host it stays dimmed, so a destructive action never runs on a plain click.

Only a host that draws and drives controls (tick-tock-controls' `ControlHost`) turns them on (`controlsAvailable`). Without one, levels of more than eight are plain lists and control slices other than flips are dimmed, exactly as with version 1.

**A type this engine doesn't know**, from a menu made for a newer one: the slice keeps its place, dimmed, and can never be chosen, not even after `setEnabled(path, true)`, since nobody can say what choosing it would do. The rest of the menu works. `readMenu()` gives a warning, and `writeMenu()` writes the type back as it was. A `control` without a `type`, or a root of an unknown type, is still refused.

### An action that stays

`"action": {"type": "music.open", "stays": true}` on a plain leaf: choosing it runs the action and **leaves the pie open**, for an action that may fail where the person should learn of it, such as starting an app. It works the same for a click, Enter, the shortcut and a held stroke that ends on the slice.

1. The host gets `activated` as ever. `PieController.pendingPath` is the slice's path, and the slice has `pending` (and `chosen`) in `levels`, so looks show it pressed.
2. Until the host answers, every other choice does nothing. Aiming, Back, Esc and a click outside work as ever; a pie that closes ends the wait.
3. The host answers:
   - **It worked:** `done()`. The pie closes as after any choice.
   - **It didn't:** `done("Elisa did not start")`, translated. The pie stays open, the slice can be chosen again, and the hub names the slice with that text as its line (`actionError`) until the aim moves. Looks announce it.

There is no time limit: the host always answers. If that took long, the person may have closed the pie and opened another, so the host checks `pendingPath` before it calls `done()`.

An engine before this ignores `stays` and closes the pie.

### Changing one slice

`PieController.setItem(path, json)` puts an item, written as in `items`, in the place of the open pie's slice at `path`. The `id` must be the same, so the slot is too. Everything else may differ: the words, the action, whether it is a control or has items. The pie keeps its place, zoom and aim, and no opening plays. Only a slice that can no longer be chosen loses its aim.

**A slice in use waits.** That is one whose submenu, reel or control is open, or a pull slice being pulled. The item takes its place when that ends: on Back, or right after the pull was let go. What was pulled is what runs. If there were several, the newest counts, and `setEnabled`, `setDescription` and `setChecked` meanwhile change the waiting one too. A pie that closes first forgets it: the host builds the next menu anyway.

It returns false, with `lastError`, when no pie is open, no slice has that path (the root is no slice), the item can't be read, or it has another `id`. Icons chosen in System Settings are the host's to fill in, as `applyPieLayouts()` does for a whole menu.

From C++: `readMenuItem()` and `PieStateMachine::setItem()`.

### Rules the engine applies, not the menu

- **At most eight slices** per pie; a level with more becomes an A to Z reel (rule 2.21), drawn and driven by tick-tock-controls. A host without it shows such a level as a plain list.
- **Below the third level**, a submenu opens as a list (rule 2.23).
- **Pie modes** (node chain, child ring) and the edge fan never change the order of slices (rules 1.6, 1.9).

### The List form

A host can summon any menu as a themed list instead of pies (rule 2.41: with Shift held on a right-click, per app, or system-wide for screen-reader users). The menu document is the same; only the form changes. `PieController.listForm` says which form the open menu has.

**Shift+right-click, everywhere (the maintainer, 2026-12-10).** Any pie summoned from a right-button press, or its release, with Shift held opens as its list, in every component, with no code of the component's own: the engine watches its process's pointer events and takes the button and the modifiers from the event itself (not from a keyboard query, which a surface without keyboard focus cannot make on Wayland). A summon counts as triggered by the newest button press or release of the process if it comes within 300 ms of it (PLACEHOLDER); hosts summon in that event's handler, or in a handler of `PieInputArea.summonRequested`, which tick-tock-input emits from it. A plain right-click, a left-click and a summon with no pointer event of its own (Meta, a timer, D-Bus) open the pie.

**The `form` argument.** Every summon call takes it last: `summonJson(json, x, y, mode, isHome, buttonHeld, zoomKey, form)`, `summonFanJson(…, anchorRadius, slicesUnderAnchor, hostRect, form)`, `summonRingJson(…, buttonHeld, zoomKey, form)`; from C++, `summon(…, SummonForm)` and `summonAnchored(…, zoomKey, SummonForm)`.
- `"auto"` (or empty; `SummonForm::Auto`): the usual pie, or the list on a Shift+right-click.
- `"list"` (`SummonForm::List`): always the list. For a host that knows Shift was held when the engine's process could not see it: a summon from another process (context-pies' Qt bridge, the KWin title-bar hook, a D-Bus summon method) or from an event that does not reach a Qt window of this process. It passes `"list"` when that event had Shift and the right button, as `summonFormFor()` decides.
- `"pie"` (`SummonForm::Pie`): always pies, whatever the trigger.
- Anything else is refused with `lastError`.

Surfaces without keyboard focus, such as a layer-shell panel, need nothing more. The live walk of 2026-12-10 found that their clicks carry Shift too.

- Every level is a list: the root, every submenu and levels of more than eight (no A to Z reel). Control slices still open in the list's place (rule 2.7); flip and pull slices behave as in a pie.
- Placement, as a classic menu (interpretation; the design documents do not draw it): the first list opens just right of and below the summon point, on its left where the right has no room, and moved up only as far as it must where the bottom has none (never flipped whole above the pointer, as a classic context menu does), so the pointer always starts outside it. A held summon press released there chooses nothing and the list stays open; a press dragged onto a row and released there chooses it. A submenu opens beside its row, on its parent's left where the right has no room. Only the newest list takes the pointer; Back (Esc) returns to the one before.
- Zoom: the list scales with the menu's remembered zoom, under the same key as its pie (`docs/zoom.md`). A host that wants a separate size passes its own key.
- A fan or ring summoned as a list drops its shape: a fan's list opens beside its apex, a ring's beside the content it would have ringed, from the content's top right corner (interpretation).
- The look (rule 2.42, plate p. 60): the first list has a header naming the target, the root's `label` (and its `description`), above its first row (`Metrics::listHeaderHeight`, 58, from the plate); a root with no label gets none. Separators (`separator`, `section`) are short rows of their own. Neither aims anything. Looks read every row's top as `rowY` (`docs/looks.md`).
- Accessibility: each list is a `PopupMenu` of `MenuItem`s with their states, as any level (`docs/accessibility.md`); from the keyboard, as in a pie, tick-tock-input's keys call `step` (row by row, skipping dimmed rows), `select` and `back` (Esc: back a level, then closed; rule 1.12).

## The document

A menu document is UTF-8 JSON with three top-level keys:

```json
{
  "format": "org.ticktock.menu",
  "version": 1,
  "menu": {
    "id": "windows",
    "label": "Windows",
    "description": "3 open windows",
    "items": [
      {
        "id": "window:9f3c",
        "label": "Report draft",
        "icon": "org.kde.kate",
        "description": "Kate",
        "action": { "type": "window.activate", "args": { "window": "9f3c" } }
      }
    ]
  }
}
```

The full example, read by the format test, is `docs/examples/window-list.json` (an illustration of the window list pie of milestone M1, not a design). A version 2 example with controls is `docs/examples/controls.json` (an illustration, not a design).

## Versions

- `version` is a whole number. This library reads every version up to `MenuFormatVersion` and writes `MenuFormatVersion`.
- A document from a **newer** version is refused with a message to update, never half read.
- Within a version, **unknown keys are ignored with a warning**, so a later version can add optional fields that older readers skip. A change that older readers must not ignore (a new required field, a changed meaning) needs a new version number and a migration in `menuformat.cpp`.
- Every change, additive or not, goes through a pull request reviewed by tick-tock-shell, and this file records it below.

## Validation

`readMenu()` refuses a document when it is not JSON, has another `format`, has a newer or malformed `version`, has fields of the wrong type, an item without an `id` or `label`, two siblings with the same `id`, or a submenu with an action. Each error names the item by its id path, for example `home/apps/files: id used twice among its siblings`.

## Using it from C++

```cpp
#include <TickTock/PieEngine/menuformat.h>

const auto result = ticktock::pieengine::readMenu(json);
if (!result.menu) { /* result.errors */ }
```

Components can also build `Menu` values directly in code; `validate()` checks the same rules.

## Layouts per form

A pie's slices may be arranged differently in each form it opens in (tick-tock-themes, `docs/pie-layouts.md`, "Forms"; the Full pie, Fan and Half-fan tabs of System Settings → Pies). The form is decided when the pie opens, by the edge and corner rule (rule 1.6) or by the host's anchor, so the menu carries the fan orders and the engine picks:

- a full pie (and a list, reel or control) shows `items` in their own order;
- an edge fan shows `layouts.fan`; without it, `items` in their own order;
- a corner fan shows `layouts.corner`; without it, `layouts.fan`; without that, `items` in their own order.

Entry k is slot k along the sweep from the fan's counter-clockwise end: an edge fan on the bottom edge runs from 9 o'clock to 3, on the left edge from 12 to 6, on the top edge from 3 to 9; a corner fan likewise from its counter-clockwise end (bottom-left: 12 to 3). `"empty"`, an id no child has, a gap child, or a child named twice keeps its slot empty: its sector stays, nothing is drawn there and nothing is aimed. A child that no entry names is not on that form's pie, and its shortcut does nothing there. A list that names no child counts as absent. Slices keep their item's index, so `chooseItem`, `setDescription` and the level maps (`index`) mean the same item in every form; keys step along the drawn order. A list with more than eight slots is shown as given (rule 2.21).

Owners whose pies are edited in System Settings fill `layouts` with `applyPieLayouts(menu, pieId)` (`menuformat.h`): for each level it takes the stored `[Layouts]` key of ticktockrc (`<pie id>@fan`, `<pie id>@corner`, a submenu `<pie id>.<submenu id>@fan`), else, for the root, the descriptor's `layoutFan` and `layoutCorner` (`tick-tock/pies/<pie id>.json`). The engine does the rest of the fallbacks above. It also sets the icons the person chose in System Settings (tick-tock-themes, `[Icons][<pie id>]`; a submenu `[Icons][<pie id>.<submenu id>]`): each key is an item's `id`, the value a theme icon name or an absolute image path that replaces the item's `icon` in every form, on the slice, in the hub and in the preview pill. App and folder slots are keyed by their whole layout entry (`app:<desktop id>`, `folder:<URL>`), so an owner gives such items that entry as their `id`. Build the menu and call it at each summon (or on the owner's `KConfigWatcher` change) to pick up live changes. The full pie's own order (`<pie id>`, the descriptor's `layout`) is still the owner's to build into `items`.

**What a live pie dims, for the settings preview** (audit LW-40). Each time a `PieController` shows a pie that System Settings edits (one with a descriptor, `tick-tock/pies/<pie id>.json`), it records, under its `pieId` or else its menu's root `id`, which slices it draws dimmed: disabled (`enabled: false`), or a control its host cannot run. It records this for every level, together with each one's `description` as the reason. A live `setEnabled()` updates the record. Gaps and slices that are only `busy` don't count. The record is per pie id, in any process, and is the engine's own state (`ticktockstaterc` in the XDG state folder): read it only with `PieController.dimmedSlices(pieId, submenuPath)`, which maps each dimmed id to its reason and is empty for a pie never shown. Owners whose root id is the pie id need do nothing; others set `pieId` (The Timepiece: its `status` menu is the pie `timepiece-status`, its `tray` menu the pie `timepiece`). A submenu's own descriptor (`window.move-to`) is read as the parent pie and a path: `dimmedSlices("window", ["move-to"])`. A preview that summons the same pie id sets `recordDims: false`, so its own pie never replaces the live record. It then maps its slots to the live ids (`music`, `app:<desktop id>`, `folder:<URL>`) and dims those (`enabled: false`).

## Changes

| Version | Date | Change |
|---|---|---|
| 1 | 2026-11-29 | First version (milestone M1). |
| 2 | 2026-11-29 | Controls are slices: `control` (type, binding, args) and `checked` on items; control slices and long levels open in the pie's place; flip slices are switches. Proposed by tick-tock-controls (milestone M3). Additive: version 1 documents read unchanged, and a version 1 reader refuses version 2 rather than showing a dial as a plain slice. |
| 2 | 2026-12-08 | Additive: `checked` also on plain slices, as a radio group's current choice (tick-tock-timepiece, audit LW-38). Engines before this refuse such a document ("only a flip slice can be checked"). |
| 2 | 2026-11-30 | No format change. Pull slices can be aimed where a control host draws them, and run only through `confirmPull` after the pull past the rim (rule 2.14); before, they were always dimmed. |
| 2 | 2026-11-30 | No format change. Any menu can be summoned in the List form (rule 2.41; "The List form" above). |
| 2 | 2026-12-01 | Additive: `busy` on items (a spinner, dimmed, not choosable), for lists still loading (decision 46). Version 1 documents read unchanged; a version 1 reader warns about `busy` and skips it. |
| 2 | 2026-12-02 | Additive: `accessibleDescription` on items, the text a screen reader says in place of `description` (empty: nothing). A version 1 reader warns and skips it. `setDescription(path, text[, accessibleDescription])` sets both live; leaving the third out clears it. |
| 2 | 2026-12-04 | Additive: `gap` items, empty slots that keep every other slice's direction (rule 2.30), for edited pie layouts. A version 1 reader warns about `gap` and skips it. |
| 2 | 2026-12-04 | Additive: `badge` on items, a short mark drawn on the slice's rim (plate nt-history). A version 1 reader warns and skips it. |
| 2 | 2026-12-04 | Additive: `layouts` on submenus and the root (`fan`, `corner`): the slot order when the level opens as an edge or corner fan ("Layouts per form"). A version 1 reader warns and skips it. `applyPieLayouts()` fills it from ticktockrc and the pie's descriptor. |
| 2 | 2026-12-04 | Additive: `kind` on items; `"app"` makes the hub preview the aimed app's icon (rule 1.3). A version 1 reader warns and skips it. |
| 2 | 2026-12-16 | Additive: the control type `music`. Engines before this refuse a menu that has it. |
| 2 | 2026-12-16 | A control type the engine doesn't know no longer refuses the whole menu: that slice is dimmed, with a warning. |
| 2 | 2026-12-23 | Additive: the control type `calendar`, a month of days with their events in the pie's place (the Timepiece's Calendar slice; the maintainer, 2026-12-22). No binding needed; `args` may name the event plugins. An engine before this dims it (2026-12-16). |
| 2 | 2026-12-16 | Additive: `stays` in an `action`: choosing it leaves the pie open until `done()` or `done(error)`. An engine before this ignores it and closes. |
| 2 | 2026-12-16 | No format change. `setItem(path, json)` replaces one slice of the open pie in place. |
| 2 | 2026-12-16 | Additive: `appId` on items, the desktop file id of the app the item starts or stands for. Levels, slices and `PieController.hubAppId` carry it to looks. An engine before this warns about `appId` and skips it. |
| 2 | 2026-12-17 | Additive: `separator`, `section` and `radio` on items (rules 2.25, 2.42), for the themed list's separator rows and radio dots. The List form's first list has a header naming the target, and separators get rows of their own; slices carry `rowY`, list levels `headerHeight` and `height`. An engine before this warns about the keys and skips them. |
