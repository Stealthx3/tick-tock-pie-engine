# The menu model and its data format

**Shared interface, owned by tick-tock-pie-engine.** Every component that builds a pie (home, context pies, the Timepiece, windows, the Table) hands the engine a menu in this model. A change to it is opened here as a pull request and reviewed by tick-tock-shell, the integration project, before it merges (CLAUDE.md, "Shared interfaces"). The format carries a version number from its first release (plan section 4; case study p. 10, the lesson of Kando's schema migrations).

Format version: **1** (milestone M1). Code: `src/core/menu.h` (the model), `src/core/menuformat.h` (reading and writing).

## What a menu is

A menu is a tree of items. The root names what the pie was summoned on: the hub shows its label at rest (rule 1.3). The root's items are the first level of slices, **clockwise from the top**: item 0 points to 12 o'clock and the rest follow clockwise, evenly spaced. An item with items of its own is a submenu; one without is a leaf, and choosing a leaf reports it to the host with its action.

The model holds no geometry and no look: where slices point on screen, edge fans and zoom are the layout engine's job (`geometry.h`), and the look is the theme's (rules 1.17 to 1.19).

| Field | Type | Required | Meaning |
|---|---|---|---|
| `id` | string | yes | Stable among its siblings. Slices keep their place by id (rule 2.31), so an id must not change between two openings of the same menu. Unique among siblings. |
| `label` | string | yes | The item's name. The hub shows it while the slice is aimed (rule 1.3). |
| `icon` | string | no | A freedesktop icon name. Slices use icons where one fits (rule 1.13); without one, the label is the fallback (rule 1.14). |
| `description` | string | no | The hub's line of metadata while aimed (rule 1.3). On the root: the metadata at rest. |
| `shortcut` | string | no | A key combination that quick-selects the slice while its pie is open, written as Qt writes it (`Ctrl+X`, `Alt+F`, `Meta+1`). Opened from the keyboard, each slice shows its combination (rule 2.35). Which modifier carries what is an open point in the matrix. |
| `enabled` | boolean | no, default `true` | `false`: the item stays in its slot, dimmed, and cannot be chosen (rules 2.28 and 2.30). Never leave an item out to disable it: that would move the slices after it and break learned strokes. |
| `action` | object | leaves only | What the host runs: `type` (string) and `args` (object of strings). The engine never runs actions. Types are defined by the component that builds the menu, for example `window.activate` with `args.window`. A submenu cannot have an action. |
| `items` | array of items | no | Present and not empty: the item is a submenu. |

### Rules the engine applies, not the menu

- **At most eight slices** per pie; a level with more becomes an A to Z reel (rule 2.21). Until tick-tock-controls has the reel, the engine shows such a level as a plain list (a placeholder).
- **Below the third level**, a submenu opens as a list (rule 2.23).
- **Pie modes** (node chain, child ring) and the edge fan never change the order of slices (rules 1.6, 1.9).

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

The full example, read by the format test, is `docs/examples/window-list.json` (an illustration of the window list pie of milestone M1, not a design).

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

## Changes

| Version | Date | Change |
|---|---|---|
| 1 | 2026-11-29 | First version (milestone M1). |
