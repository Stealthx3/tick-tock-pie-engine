# Geometry and looks: the look contract

The engine decides where everything is; a look decides how it is drawn. The engine owns layout, hit testing and the state machine (`src/core`); a **look** is a QML component that draws what the engine has laid out, and nothing else (case study p. 71, "geometry in the engine and looks in the theme"). Themes (tick-tock-themes, which owns the theme format) provide looks; the engine ships only `PlaceholderLook`, a plain look for tests and for hosts without a theme.

This split is what keeps rule 1.19: a theme never changes slice order or how the pie behaves. A look gets the laid-out levels to read; it never sees the intents (pointer, keys, select, back), so it cannot move a slice, change a direction, resize a hit target or change what a slice does. Zoom, edge fans and both pie modes stay the engine's (rules 1.6, 1.9 and 1.15).

## Using a look

```qml
import org.ticktock.pieengine
import org.ticktock.themes   // or any module that provides a look

PieView {
    controller: pie            // the PieController the input layer drives
    motionScale: 1             // the effective speed for every effect (the setting, or an override)
    look: Component { ThemedLook { theme: currentTheme } }
}
```

`PieView` creates one item from `look` (or from `PlaceholderLook` when `look` is null), sized to the view, and recreates it when `look` or `controller` changes. `PieView.lookItem` is the item drawn now. Input goes to the `PieController` from the input layer (tick-tock-input's `PieInputArea`), never through the look.

## What a look must declare

| Property | Type | Set by PieView |
|---|---|---|
| `controller` | `required property PieController` | at creation |
| `motionScale` | `property real` (optional) | bound to `PieView.effectiveMotionScale`: the animation speed for every effect, 1 is Standard (today's feel), 0 is Off (no animation), larger is slower. It follows the user's setting unless the host overrides it (`docs/animation-speed.md`). |
| `slicesContentHidden` | `property bool` (optional) | bound to `PieView.slicesContentHidden`. While true, draw nothing on the slices: no icons, labels, chevrons, badges, spinners or preview pill (list rows: no text). Draw no text or icon in the hub either (nor on a hubless fan's plate). Keep drawing the disc, slice fills and borders, rim, ticks and the hub's disc, so the host can fade them with the view's opacity. A host sets it while it draws its own copies of the slice icons, such as home-search's pie-to-search morph, where the icons fly into the list's rows and the hub becomes the search field. |
| `speed` | `property QtObject` (optional) | `PieView.speed`: one factor per pie effect (`opening`, `closing`, `aimHighlight`, `hubLabel`, `swap`, `submenu`, `zoom`), and `controls` for flip switches (`[Controls] ControlsSpeed`); multiply each effect's Standard duration by its own. |

## What a look may read

Everything on `PieController` that is a property or a notification. It may not call `summon*` (including `summonFanJson` and `summonAnchored`), `pointer*`, `step`, `select`, `back`, `goHome`, `quickSelect`, `zoomBy`, `dismiss`, `setChecked`, `setDescription` or `setEnabled`, and it may not set `rememberZoom` or `zoomKey`, or call `RememberedZoom`'s setters or resets. It may read `RememberedZoom` (docs/zoom.md).

| Read | What it is |
|---|---|
| `levels` | One map per open level, oldest first: `x`, `y` (the hub, or a list's top-left corner), `form` (`Full`, `EdgeFan`, `CornerFan`, `List`, and with menu format version 2 `Reel` and `Control`; `Arc` for a child ring, a short arc outside the slice it came from: draw only its slices' sectors, from `spanStart` over `span`), `spanStart`, `span`, `hubRadius`, `hubTextX`, `hubTextY` (where the hub's text goes: the hub's centre, but in an edge or corner fan half the hub's radius out along the fan's centre line, in the hub's visible half; plates ct-status, ct-trayapps), `hubless`, `hollow`, `homeDotRadius`, `innerRadius`, `anchorRadius` (a fan under a host widget such as the clock, `summonFanJson`'s `anchorRadius`: the widget's radius, which is also `hubRadius`, the dead zone; the slices' fill then starts at `innerRadius`, 0 when it reaches the apex, so draw it from there under the widget with no gap; place icons and labels past `max(innerRadius, hubRadius)`; 0 for any other level), `radius`, `rowHeight`, `width`, `newest`, `nodeRadius`, `label`, and `slices`: one map per slice with `index`, `from`, `to`, `center` (degrees clockwise from 12 o'clock), `enabled`, `label`, `icon`, `iconX`, `iconY`, `iconRadius`, `iconSize` (the icon's box: the largest upright square wholly inside the slice's annular sector, centred on its direction at `iconRadius` from the level's centre; `iconX`, `iconY` is its centre. Draw the icon no larger than `iconSize`, so it is never clipped in a narrow fan or a child-ring arc; 0 in a list; `PieIcon` in this module draws an icon name or file and says whether it exists, `valid`), `iconSmall` (`iconSize`, the icon's on-screen side with zoom applied, is below `PieController.minIconSize`, a fixed 16 on-screen px by default and not scaled by zoom, so the icon is too small to read), `previewX`, `previewY`, `previewSize` (for such an icon, the centre of a magnified preview pill just past the rim on the slice's centre line, moved inward as far as needed to stay wholly on screen; the pill holds the icon at `previewSize`, `PieController.previewIconSize`, a fixed 28 on-screen px by default, not scaled by zoom, with a 6 px margin), `shortcut`, `submenu`, `aimed`, `chosen`, and with menu format version 2 `id`, `description`, `control`, `binding`, `flip`, `checked`, `busy`, `gap`, `badge`, `app` (the item's `kind` is "app"), `accessibleDescription` (what a screen reader says, `docs/accessibility.md`). Version 2 levels also carry `inPlace`, `hidden`, `path`, `control`, `description`, `icon` and `aimedIndex`. When `Metrics::backSlice` is on (off for now, `docs/decisions.md`), a child pie in a node chain ends its `slices` with its Back slice: `back: true`, `index` -1, named after the level it goes back to. All sizes are in logical pixels with zoom applied. |
| `backAimed` | Only with the Back slice on (off for now). The newest level's Back slice is aimed; `aimedIndex` is -1 meanwhile and `hubLabel` names the level Back goes to. |
| `listForm` | The menu was summoned in the List form (rule 2.41): every level is a list. A look may style a themed list differently from a list below the third level. |
| `metrics` | The engine's sizes at zoom 1 (`radius`, `hubRadius`, `ringWidth`, ...). Constant; the laid-out `levels` already carry the sizes with zoom applied. |
| `open`, `home`, `mode`, `zoom` | State of the pie. `zoom` starts at the pie's remembered zoom (`RememberedZoom`, docs/zoom.md), an accessibility setting, and may change while the pie is open when the user changes it elsewhere. A look scales with it and never overrides it. |
| `hubLabel`, `hubDescription`, `hubAccessibleDescription` (what to announce), `hubIcon` (the aimed item's icon, or `go-home`/`go-previous` while `hubAimed`), `hubIsApp` (the aimed item is an app: show `hubIcon` above the name, rule 1.3), `aimedIndex` | What the hub reads (rule 1.3). In a pie made only of switches (gaps aside) whose root has no line of its own, at rest the name line is the count, "3 on", and the line below how to flip one in the words of `input` ("Click to flip", "Tap to flip", "Press Enter to flip", "Press A to flip"; plate ctl-toggles, decided 2026-12-04). A mixed pie counts nothing; there an aimed switch with no line of its own shows the same hint. Slice labels break only between words: a word too long for its slice shrinks, then elides, and is never split. During a pull past the rim it is the pie's own name with "Release early to cancel" below (plate ctl-pull). |
| `hubAimed` | The pointer is over a hub that leads home (artbook plate hub-home): `hubLabel` reads "Home" (translated), `hubIcon` is `go-home` and `hubDescription` is empty meanwhile. Light the hub as the plate does. Never on the home pie's top level; in a hollow ring only on the home dot. Only once the pointer has left the hub since the level opened, so a pie summoned with the pointer in its hub (a fan from the Timepiece's band) shows its title. |
| `backTarget` | Set by the host, not the look: what the home pie was opened from (decided 2026-12-04, plate hub-home). While the home pie is at its top level with one, `hubDescription` reads "← <target>" (spoken "Back to <target>"), the hub lights under the pointer (`hubAimed`, `hubIcon` `go-previous`), and a hub click emits `backRequested(x, y)`. |
| `pointer` | Where the pointer was last seen, in the levels' coordinates, for an aim hand that follows it. |
| `changed()` | Anything above changed: aim, levels, zoom, mode. |
| `restored()` | A control or reel in the pie's place closed back to the pie (Back, rule 2.7). Re-bloom the newest level: tick-tock-controls folds its own view at the same time. `PlaceholderLook` regrows it after 200 ms over 280 ms (looks spec, `effects.submenuBloom`, `parentRegrowDelayMs` and `parentRegrowMs`). |
| A busy slice | `slices[].busy` (decision 46): the item is still loading. Draw a spinner where its icon would be; the slice is already dimmed (`enabled` false). The spinner's motion is the theme's, at the speed of `[Animation] AllEffects` (the theme applies it); `PlaceholderLook` turns once a second, times `motionScale` (PLACEHOLDER). |
| A gap | `slices[].gap`: an empty slot (rule 2.30). Draw nothing in its sector (it keeps its `from`, `to` and `center`), and set `Accessible.ignored`. It is never aimed (`enabled` is false). |
| A badge | `slices[].badge` (plate nt-history): a short count or mark. Draw it as a small badge on the slice's rim, and add it to the slice's accessible description after a comma ("Sam: Dinner at 7?, 3"). Empty: none. |
| A change of form | Not a signal: a level's `form`, `spanStart`, `span` and slice angles change while it is open (a zoom step near an edge turns a pie into an edge or corner fan, and back). Animate it (decided 2026-12-01): slices keep their index, so a look can swing each one to its new angle the short way round. `PlaceholderLook` does so in 240 ms (PLACEHOLDER, borrowed from `effects.zoomStep`). |
| `activated(path, actionType, actionArgs)`, `closed(reason)`, `homeRequested(x, y)` | Events a look may answer with motion or sound (a select chime, a close fold). |
| Screen readers | Not a property: every look follows the slice convention in `docs/accessibility.md` (roles, names, states) and announces the aim as it changes (decided 2026-12-01). |

## Closing: hosts wait for the look

A pie closes in the engine at once (`closed(reason)`): what it chose has already run, and the one-pie rule's `org.ticktock.ActivePie` is released. The look's close motion (Ember's close, 220 ms, and the selection's rim flash, 320 ms; motion studies) plays after that, so the host must keep the pie's surface up until the look is done.

- **Hosts:** hide or destroy the surface on `PieView.closeFinished(reason)`, never on `PieController.closed`. `PieView.closing` is true in between. Summoning again before then cancels it, and no `closeFinished` follows.
- **Looks** with a close motion declare `property int closeMs` (the longest it takes) and/or `signal closeDone()` (emitted when it has played). PieView waits for `closeDone()` or `closeMs`, whichever comes first, and never longer than `PieView.maxCloseMs` (2000). A look with neither, such as `PlaceholderLook`, closes at once (next event-loop turn).

## Rules for looks

- An aimed app (rule 1.3): while `PieController.hubIsApp` is true, the hub (or the plate past a hubless fan's apex) shows `hubIcon` above `hubLabel`. Other aimed items show no icon in the hub.

- Icon first, label as the fallback (rules 1.13, 1.14): a slice with an icon shows only its icon, fitted to `iconSize`; no label under an aimed icon, since the hub names it. A slice with no icon, or one that does not exist, shows its label (decided 2026-12-04).
- A small icon is magnified for the aimed slice only: when the aimed slice's `iconSmall` is true, draw its icon at `previewSize` on a pill centred on `previewX`, `previewY`, appearing and leaving with the aim highlight's timing. No pills for slices that are not aimed (decided 2026-12-04). A theme may set `minIconSize` and `previewIconSize` on the controller.

- **Draw where the engine says.** Slices sit in their sectors (`from` to `to` around `center`), between `innerRadius` and `radius`; the hub has `hubRadius`. A look may draw any shape inside that (petals with gaps, buttons on an orbit, outlines), but the targets stay the engine's: they run from the hub to the screen edge whatever is drawn (rule 1.12).
- **End on the same layout.** An opening or a submenu may animate in any way, but it ends with every slice in its own direction, so a practiced stroke lands on the same slice in any look (artbook p. 28).
- **Never hold input back.** The engine has already chosen by the time anything animates; a choice made during an animation counts at once.
- **A hubless fan** (`hubless` true: a pie opened from The Timepiece, whose widget takes the hub's place, rule 4.2): draw no hub; put the hub's text (`hubLabel`, `hubDescription`) on a plate just past the rim on the fan's center line (`spanStart + span / 2`). `hubRadius` is then the dead zone around the apex, not a drawn hub. `PlaceholderLook` shows one way.
- **A hollow ring** (`hollow` true, rule 2.32): a pie opened around content that must stay in view (a thumbnail, a file icon, a text selection, a small widget). Draw no hub disc: the opening (`hubRadius`, equal to `innerRadius`) is a viewport onto the content. Draw the slices on the thin rim between `innerRadius` and `radius`, and the dot that leads home (`homeDotRadius`) in the middle. With `hubless` also set, the hub's text goes on the plate straight below the ring (rule 2.39, plate p. 123), placed as for a hubless fan (the center line of a full ring points down). Otherwise the look puts it in the opening without hiding the content. `PlaceholderLook` shows one way (object names `homeDot`, `plate`).
- **Controls are drawn by tick-tock-controls** (menu format version 2): a level of form `Reel` or `Control` is a control in the pie's place, and a level with `hidden` set was replaced by one; a look draws neither. A flip slice (`flip`) shows `checked` as its on or off state; `PlaceholderLook` turns it over like a card when it flips and only outlines it when aimed.
- **A look holds no menu data of its own** and does not reorder, hide or add slices. A dimmed slice stays in place, dimmed (rules 2.28, 2.30).
