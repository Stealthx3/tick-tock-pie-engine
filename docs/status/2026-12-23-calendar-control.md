# 2026-12-23 · The calendar control type (feat/calendar-control)

**Status:** ready for review. The Timepiece's missing tools, line 24 (decided by the maintainer, 2026-12-22): "a Calendar slice in the Timepiece pie opens a month view in the pie's place, as the dial does, with events from KDE's calendar where one is set up."

## What changed

- The menu format's control type `calendar` (version 2, additive): it opens in the pie's place, as a pie of its own (form `Control`), like the dial and the music control. It has no items and no action, and needs no binding; `args` may name the event plugins. tick-tock-controls draws and drives it.
- Without a control host it is dimmed, as every control other than flips is. An engine before this one dims it as a type it does not know (2026-12-16), and the rest of the menu works.
- `docs/menu-model.md`: the type's row, the in-place list, the version history.

## Tests

- `liveitems`: the name both ways; no action or items allowed; it opens in the pie's place with a control host, and is dimmed without one.

## Interface needs

- tick-tock-controls: the calendar control (its own pull request).
- tick-tock-timepiece: the Calendar slice (its own pull request).

## Review (2026-12-23, the calendar thread)

- The format reader's message for a `control` without a type now names `calendar` among the types.
- Comments that said every control but music has a binding now name the calendar too (`menu.h`, `piecontroller.cpp`); its zoom is remembered under `control/calendar`.
- All 20 engine tests pass in `ticktock-dev:arch-plasma`.
