<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# One pie at a time

The maintainer, after the Dell test of 2026-12-01: "Only one pie should be able to be opened at a time." Rule 1.11 already implies it: while a pie is open, all hardware input goes to it until it is dismissed. Every host runs its own engine in its own process, so the rule is in the engine, and every host gets it by linking it. No host needs to opt in.

## The rule

- **The newest pie wins.** When any pie opens, through any `summon*` call, every other open pie closes at once. That holds in the same process and in any other process of the session.
- **A pie that is closed this way chooses nothing.** It emits `closed(Dismissed)`; no `activated` and no `toggled`.
- **A control or reel open in its place closes with it** (rule 2.7). `controlActive` goes false, and tick-tock-controls folds its view on `closed`, as for any other close.
- **The same pie summoned again** stays open: it is the newest already.
- **In one process, the old pie closes first.** Its `closed(Dismissed)` comes before the new pie opens, so a host that shows its pies on one surface never has the old pie's close hide the new one. Across processes the close follows the bus and arrives later, in the other process.
- The hub's swap to the home pie (rules 1.4 and 1.5) needs nothing extra. The home pie opening closes the pie it was asked from.

## How

`ActivePie` (`src/renderer/activepie.h`), called by `PieController` on every summon and close:

- **Across processes:** while a pie is open, its process owns the session bus name `org.ticktock.ActivePie`.
  - It asks for the name with replacement allowed (`RequestName`, flags: allow replacement, replace existing, do not queue).
  - A process that loses the name (`NameLost`) dismisses its pie.
  - On close, the name is released.
  - The calls are asynchronous, so a summon never waits on the bus. The bus daemon orders them, so the newest pie always ends up owning the name.
- **Within a process:** the newest `PieController` dismisses the previous one directly. The bus cannot see two pies of one process.
- **Without a session bus**, only the in-process rule applies.

## For hosts

- Treat `closed(Dismissed)` as you already should: hide the pie's surface and release any keyboard or pointer grab. Run nothing.
- Nothing else is needed. A host must not reopen its pie because another one took over.
- Another process may also watch `org.ticktock.ActivePie` (`NameOwnerChanged`) to know whether any pie is open.

## Exceptions

The design documents state none (checked 2026-12-01: artbook rules, case study, decision log, device and input matrix, motion brief). The Timepiece and the window overview are not pies, and controls and reels open inside their pie. An exception would be a design decision; it would get a per-pie flag, not a guess.

## Tests

`tick-tock-pie-engine.renderer.one-pie`, run under its own session bus (`dbus-run-session`):

- Two pies in one process: the newer wins, and back again.
- An open dial closes with its pie.
- Across processes: the test runs itself with `--child` as the second process.
  - A opens; then B in the other process opens.
  - A closes with `Dismissed` and runs nothing, and B owns the name.
  - A opens again; B's pie closes the same way.
  - Closing A releases the name.
