<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Decisions

Decisions for this component taken by the maintainer (relayed by the integration session, tick-tock-shell), newest first. The design documents stay the source of truth. A decision here answers a question they left open, and it goes back to the owning document (the decision log) through the integration session.

## 2026-12-01: Each pie remembers its own zoom, as an accessibility setting

**Question:** decision log, "Zoom": whether a pie remembers its zoom per device, per app or not at all (plan section 5, open point "Remembered zoom and its limits").

**Decision:** every pie and The Timepiece remember their **own** zoom, per device, and keep it across summons and sessions. It is an accessibility setting, in the maintainer's words: "This preference is an accessibility feature, and user preference for each element is liable to change." So:

- each value is persisted reliably and at once, and is never reset silently (a version bump or a menu change keeps it);
- a change made by zooming takes effect live, in every process;
- it can be set outside the gesture: a documented per-key API and config, so the shell's settings can show each element's zoom with a reset for one element and a reset for all;
- it stays reachable without a pointer (keyboard zoom, device and input matrix);
- the 0.5 to 3.0 limits stay, unless accessibility reasons argue for wider ones; such a change is proposed, not made.

The same day, an earlier form of this decision ("Remember everywhere": one zoom shared by every pie) was replaced by this one before it was merged.

**Built as:** `docs/zoom.md` (store `ticktockrc [Pie][Zoom]`, key list, API, settings page input). Pull request: [Stealthx3/tick-tock-pie-engine#10](https://github.com/Stealthx3/tick-tock-pie-engine/pull/10).
