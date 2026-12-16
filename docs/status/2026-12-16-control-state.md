<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# The morph to a control: its state (2026-12-16, branch control-state)

The engine's part of the morph from a pie to a control, approved by the maintainer on 2026-12-16 ("Build the morph now actually."). Nothing visible changes with this alone.

- **`PieController.controlMorph`**, off by default: `ControlHost` turns it on.
- **`controlState`**: `NoControl`, `Waiting`, `Ready`, `Settled`, with its own notice, `controlStateChanged()`, so nobody reads `levels` again for the steps between. It is new before the `changed()` that announces a control.
- **`controlReady()` and `settleControl()`**, for `ControlHost`. Neither does anything in the wrong state.
- **Every way out of `Waiting`** leaves nothing behind: Back, a dismissal, a swap, another summon. Nobody calling `controlReady()`: settled after 3 s (PLACEHOLDER), with a warning.
- Only a control opened from a slice of a drawn pie or fan morphs. One opened from a list, or a reel as the root, is settled from the start.
- What the look draws from was there already: the hidden level with its `chosen` slice, and `controlCenter`, `controlRadius`, `controlHubRadius`.
- `docs/looks.md`, "The morph to a control", says who does what in each state.

Tests: `renderer.control-state` (the steps, the way each state is announced, four ways of leaving, the time limit, what doesn't morph).

## Interface needs

- **tick-tock-themes:** gather and hold on `Waiting`, give way on `Ready`. Next PR.
- **tick-tock-controls:** turns it on, makes the view after the look's first frame, reports ready, settles on input. The PR after that.
