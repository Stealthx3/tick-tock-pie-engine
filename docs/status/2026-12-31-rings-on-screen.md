# Child rings stay on the screen (2026-12-31, branch `feat/handheld-rings`)

For a PC handheld, whose touch screen opens submenus as child rings. What was decided and why: `docs/decisions.md`, 2026-12-31.

| | Before | Now |
|---|---|---|
| A ring with too little room for any turn | Ran off the screen | Its slices get narrower, down to 12 degrees |
| No room even then | The same | A list beside its slice |
| A level below such a list | An arc round nothing | A list beside its row |
| The level too deep for a ring | A list over the hub | A list beside its slice |
| A ring's name in the hub of a fan at an edge or in a corner | In the hub's middle, cut by the screen's edge | In the part of the hub that shows, as the fan's own |

- **Who gets it:** a finger, a touchpad and a controller. The mouse and the pen open node chains, and the keyboard's rings are as they were.
- **Fit,** over a grid of places and every slice, at zoom 1, 1.25 and 1.5, three levels deep: nothing outside any more on 1280x800 at a scale of 1, 1.25 and 1.5, and on 1920x1080. That counts what a look draws past the rim.
- **Tests:** `core.statemachine` `childRingsStayOnTheScreen` and `listBelowTheRingsIsBesideItsSlice`; `renderer.pieview` `aRingsHubTextStaysInTheFansHub`. All three also hold the keyboard's rings to what they were.

**Open points**

- The keyboard's rings near a screen edge still run off it, and their name in the hub is still cut there, on every machine.
- With a ring open, a tap on a slice of the inner pie chooses in the ring, by direction (rule 1.12): outside the arc, its nearer end. For a finger, which sees the inner slices and can touch them, that may surprise.
- 12 degrees is a guess, not tried with a real finger.

Interface needs: none. The other surfaces work with the engine before this, with rings that may run off the screen.
