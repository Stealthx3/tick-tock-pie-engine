# Status

## Milestone M0 (Groundwork): done, in review

Pull request from branch `m0-groundwork`:

- CMake skeleton with the layer split (plan section 4): a core target (`src/core`, `TickTock::PieEngineCore`, C++ standard library only), a renderer QML module (`src/renderer`, `org.ticktock.pieengine` on Qt Quick, linking the core). All of it is a placeholder: the core only reports its version, and the QML module only exposes it as `ModuleInfo.coreVersion`.
- One placeholder test (`tick-tock-pie-engine.core.version`).
- An exported, versioned CMake package: `find_package(TickTockPieEngine 0.1 REQUIRED)`; `tests/consumer` checks it after install.
- CI: `plasma-free` jobs on Arch Linux containers, and a REUSE lint job.
- Build and test commands in `CLAUDE.md`; workstation standards (lab, PII, phone alerts) set up.

Checked in the lab guest (2026-11-29): builds and passes its test on its own and inside the tick-tock-shell integration build, with no Plasma installed; the installed package is found by `tests/consumer`.

## Next

M1 starts here with Prompt 2 in `tick-tock-shell/docs/handoff/starting-prompts.md`: the menu model and its versioned data format (`docs/menu-model.md`), then the engine, the placeholder renderer and the check of the pointer position when Meta is pressed.

## Open points

- See the release 1 plan, section 10, for design points this component touches.
- Placeholder names chosen at M0 by the integration session, not by a design document: CMake package `TickTockPieEngine`, targets `TickTock::PieEngineCore`, QML URI `org.ticktock.pieengine`. To confirm or rename before other projects depend on them.
- Toolchain minimums (CMake 3.24, Qt 6.8, KDE Frameworks 6.13) are the lowest that Debian 13 brings; whether release 1 needs lower or higher ones follows from the 6.6 LTS question (plan section 10).
- The plan lists layer-shell-qt for the pie surface. layer-shell-qt is released with Plasma, so by the KDE foundations layer table it is host code, not renderer code. Where the pie surface lives (a host target here, or in tick-tock-shell) is open; M0 has no host target in this project.

## Interface needs

- None recorded yet.
