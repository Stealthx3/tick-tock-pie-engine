// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer's view of the engine: a QML-facing wrapper around the core's
// PieStateMachine. It exposes the laid-out levels for PieView.qml to draw and
// takes intents from the input layer (tick-tock-input). It interprets no raw
// device input itself.

#pragma once

#include <QObject>
#include <optional>
#include <QRectF>
#include <QTimer>
#include <QVariantList>
#include <qqmlregistration.h>

#include <statemachine.h>

class QVariantAnimation;

class PieController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(bool home READ isHome NOTIFY changed)
    /// The layout's mode. Set by the input layer as the active input changes;
    /// while a pie is open the new mode applies at the next submenu, Back or
    /// zoom, so slices never move under a gliding pointer (audit LW-30), and
    /// reading it gives the mode the open pie is laid out in until then.
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY changed)
    /// The input in use, for wording that names it (the maintainer,
    /// 2026-12-04): "mouse" (the default), "touchpad", "touch", "pen",
    /// "keyboard" or "controller". The input layer (tick-tock-input's
    /// PieInputArea) sets it as the active input changes; anything else reads
    /// as "mouse".
    Q_PROPERTY(QString input READ input WRITE setInput NOTIFY changed)
    /// Below this icon side a slice's icon is too small to read: its map says
    /// `iconSmall` and the look shows a magnified preview of the aimed slice
    /// past the rim (decided 2026-12-04). In logical px at the reference text
    /// size (10 pt at 96 DPI), not scaled by zoom; the bar used is this times
    /// `perceivedScale`. A look may set its own by declaring `minIconSize`
    /// (PieView passes it). PLACEHOLDER 24 (16 until 2026-12-13: the
    /// maintainer asked for "a more liberal range").
    Q_PROPERTY(qreal minIconSize READ minIconSize WRITE setMinIconSize NOTIFY changed)
    /// The icon side in that preview, at the reference text size (times
    /// `perceivedScale`, not scaled by zoom). PLACEHOLDER 28.
    Q_PROPERTY(qreal previewIconSize READ previewIconSize WRITE setPreviewIconSize NOTIFY changed)
    /// How large things look in this environment against the reference text
    /// size (2026-12-13, the maintainer: the bubble must "account for the DPI
    /// scaling set for the current environment"): the application font's
    /// pixel size over 10 pt at 96 DPI (13.33 px), never below 1. It follows
    /// a bigger font, a forced font DPI and font changes while running. The
    /// display's scale (devicePixelRatio, 1.25 on a scaled screen) needs no
    /// factor: sizes here are logical px, which that scale already makes the
    /// same perceived size. The bubble's bar, icon, margin and gap are all
    /// multiplied by it. A host may set it; resetting (or 0) reads the font again.
    Q_PROPERTY(qreal perceivedScale READ perceivedScale WRITE setPerceivedScale RESET resetPerceivedScale NOTIFY changed)
    /// The margin around the preview's icon and its gap past the rim, in
    /// logical px (6 times `perceivedScale`). PLACEHOLDER 6.
    Q_PROPERTY(qreal previewMargin READ previewMargin NOTIFY changed)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY changed)
    /// The open menu was summoned in the List form (summonJson's "list"):
    /// every level is a list (rule 2.41).
    Q_PROPERTY(bool listForm READ listForm NOTIFY changed)
    /// The engine's sizes at zoom 1, in logical pixels, for hosts that must
    /// know how big a pie will be before they summon it (The Timepiece's
    /// fit-or-flip check: a fan's radius is `metrics.radius * zoom`). Keys:
    /// hubRadius, radius, ringWidth, nodeRadius, commitDistanceMm (millimetres;
    /// see pixelsPerMillimetre), commitDistance (the same in pixels at the
    /// density when read; kept for older hosts),
    /// listRowHeight, listWidth, hollowGap, homeDotRadius, zoomStep, minZoom,
    /// maxZoom, minSliceArc (degrees; audit LW-11) (geometry.h, Metrics). Read only: hosts never change them.
    /// Only commitDistance changes, with the screen's density
    /// (pixelsPerMillimetre, screen), so it notifies (audit PE-09).
    Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY changed)
    /// On (the default): a summon starts at its pie's remembered zoom, zoomBy()
    /// saves the new size there at once, and a change made elsewhere (another
    /// process, the settings page) applies to the open pie live
    /// (RememberedZoom; docs/zoom.md, docs/decisions.md). Off: a summon starts
    /// at 1 and nothing is read or saved (tests, previews).
    /// A control (reel, dial, colour wheel, hub pad) has a zoom of its own
    /// (the maintainer, 2026-12-16; docs/zoom.md, "Controls"): zoomBy() while
    /// one is open changes that control only, remembered under
    /// `controlZoomKey`, and `zoom` and `levels` stay the pie's. Whatever
    /// draws the controls (tick-tock-controls' ControlHost) turns it on and
    /// then takes their place and size from the four properties below. Off
    /// (the default): a pie and its controls share `zoom`, as before.
    Q_PROPERTY(bool separateControlZoom READ separateControlZoom WRITE setSeparateControlZoom NOTIFY separateControlZoomChanged)
    /// The open control: its zoom, and its centre (in the coordinates of the
    /// levels' x and y), hub and rim at that zoom, whole on screen. Right in
    /// both modes. With no control open `controlZoom` is the pie's zoom and
    /// the rest is 0. All are new before controlGeometryChanged() says so,
    /// and before the changed() that announces an opening control. The
    /// control's entry in `levels` keeps the place and size it has at `zoom`.
    Q_PROPERTY(qreal controlZoom READ controlZoom NOTIFY controlGeometryChanged)
    Q_PROPERTY(QPointF controlCenter READ controlCenter NOTIFY controlGeometryChanged)
    Q_PROPERTY(qreal controlHubRadius READ controlHubRadius NOTIFY controlGeometryChanged)
    Q_PROPERTY(qreal controlRadius READ controlRadius NOTIFY controlGeometryChanged)
    /// The room the open control needs round its centre to be whole on screen,
    /// orbits and all: a rect about (0, 0), in px at zoom 1. Whatever draws
    /// the control sets it when the control opens, and again when it changes;
    /// `controlCenter` follows at once. Empty (the default, and again with
    /// each control): the rim and a little past it. Ignored with no control
    /// open.
    Q_PROPERTY(QRectF controlRoom READ controlRoom WRITE setControlRoom NOTIFY controlRoomChanged)
    /// What the open control's zoom is remembered under: "control/a-z-reel"
    /// for any reel, else "control/" and its binding
    /// ("control/output-volume"), or its type without one ("control/music"),
    /// wherever it was opened from. Empty with no control open.
    Q_PROPERTY(QString controlZoomKey READ controlZoomKey NOTIFY controlGeometryChanged)
    Q_PROPERTY(bool rememberZoom READ rememberZoom WRITE setRememberZoom NOTIFY rememberZoomChanged)
    /// This controller's pie, for its remembered zoom ("home", "window", ...;
    /// the key list is in docs/zoom.md). A summon call's own zoomKey wins;
    /// with neither, the menu root's id is the key.
    Q_PROPERTY(QString zoomKey READ zoomKey WRITE setZoomKey NOTIFY zoomKeyChanged)
    /// The key the open pie remembers its zoom under (empty when closed).
    Q_PROPERTY(QString activeZoomKey READ activeZoomKey NOTIFY changed)
    Q_PROPERTY(QString hubLabel READ hubLabel NOTIFY changed)
    /// The aimed item is an app (`kind` "app"), on a slice or a reel: the hub
    /// previews its icon, `hubIcon`, above its name (rule 1.3). Other items
    /// show no icon in the hub.
    Q_PROPERTY(bool hubIsApp READ hubIsApp NOTIFY changed)
    Q_PROPERTY(QString hubDescription READ hubDescription NOTIFY changed)
    /// What a screen reader says for the hub's line: the item's
    /// `accessibleDescription` when it has one, else hubDescription
    /// (docs/accessibility.md). Looks announce this, not the drawn text.
    Q_PROPERTY(QString hubAccessibleDescription READ hubAccessibleDescription NOTIFY changed)
    Q_PROPERTY(QString hubIcon READ hubIcon NOTIFY changed)
    /// The aimed item's `appId`: the app it starts or stands for, as its
    /// desktop file id, so a look can draw the theme's own icon for that app
    /// beside `hubIcon`. Empty when not known, and while `hubAimed`.
    Q_PROPERTY(QString hubAppId READ hubAppId NOTIFY changed)
    Q_PROPERTY(int aimedIndex READ aimedIndex NOTIFY changed)
    /// The dimmed slice that was just chosen (a click, a tap, a stroke that
    /// ends on it, its shortcut), or -1. Nothing ran; hubLabel names it and
    /// hubDescription says why it cannot be used, its own description or
    /// "Not available right now", for refusedMs or until something else is
    /// aimed or chosen (the maintainer, 2026-12-16). sliceRefused() is the
    /// moment, for a look's sign.
    Q_PROPERTY(int refusedIndex READ refusedIndex NOTIFY changed)
    /// The newest level's Back slice is aimed (a child pie in a node chain,
    /// decided 2026-12-01); aimedIndex is -1 meanwhile. The Back slice is
    /// the last entry of a level's `slices`, with `back: true` and index -1.
    Q_PROPERTY(bool backAimed READ backAimed NOTIFY changed)
    /// The pointer is over a hub that leads home: hubLabel reads "Home"
    /// (translated) and hubIcon "go-home" meanwhile, and a look may light the
    /// hub (artbook plate hub-home). Never on the home pie's top level; in a
    /// hollow ring only on the home dot.
    Q_PROPERTY(bool hubAimed READ hubAimed NOTIFY changed)
    /// What the home pie was opened from, e.g. "trip-photos.zip" (the
    /// maintainer, 2026-12-04; artbook plate hub-home). The host sets it
    /// before summoning the home pie from a context pie's hub. While it is set
    /// and the home pie is at its top level, the hub's line at rest reads
    /// "← <target>" and a hub click (or goHome) emits backRequested instead
    /// of doing nothing. Cleared when the pie closes.
    Q_PROPERTY(QString backTarget READ backTarget WRITE setBackTarget NOTIFY changed)
    /// One map per open level: center, form, radii, spans and its slices.
    Q_PROPERTY(QVariantList levels READ levels NOTIFY changed)
    /// The screen the pie is on, in the coordinates the intents use.
    Q_PROPERTY(QRectF screen READ screen WRITE setScreen NOTIFY changed)
    /// Logical pixels per millimetre on the pie's screen, for physical
    /// distances (the node chain's commit distance, decided 2026-12-01).
    /// By default it is read from the QScreen matching `screen` (its logical
    /// width over its physical width), or 96 DPI when the screen does not
    /// report a physical size. A host that knows better sets it; setting 0
    /// (or resetting) goes back to reading it from the screen.
    Q_PROPERTY(qreal pixelsPerMillimetre READ pixelsPerMillimetre WRITE setPixelsPerMillimetre RESET resetPixelsPerMillimetre NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    /// Where the pointer was last seen, in the same coordinates as the levels'
    /// x and y (the screen's origin subtracted), for looks that draw an aim hand
    /// following it (docs/looks.md). Read only: looks never feed it back.
    Q_PROPERTY(QPointF pointer READ pointer NOTIFY pointerChanged)
    /// The path of the slice whose action runs while the pie stays open (an
    /// action with "stays": true, docs/menu-model.md); empty: none. Its slice
    /// has `pending` in `levels`. Ask it before done() when the action took
    /// long: the person may have closed this pie and opened another since.
    Q_PROPERTY(QStringList pendingPath READ pendingPath NOTIFY changed)
    /// Why the action just chosen did not work, as given to done(error): the
    /// hub's line, with the slice's name above it, until the aim moves. Looks
    /// announce it. Empty: nothing to say.
    Q_PROPERTY(QString actionError READ actionError NOTIFY changed)
    /// Set by tick-tock-controls' ControlHost: controls and reels can be drawn
    /// and driven. Without it, long levels are lists and control slices dimmed.
    Q_PROPERTY(bool controlsAvailable READ controlsAvailable WRITE setControlsAvailable NOTIFY changed)
    /// The newest level is a control or a reel in the pie's place (rule 2.7).
    Q_PROPERTY(bool controlActive READ controlActive NOTIFY changed)
    /// The morph from a pie to the control opened from one of its slices
    /// (the maintainer, 2026-12-16; docs/looks.md, "The morph to a control").
    /// On: opening one goes through `controlState`, so that the look can keep
    /// moving while the control is being made. Whatever draws the controls
    /// (tick-tock-controls' ControlHost) turns it on and then calls
    /// controlReady() and settleControl(). Off (the default): an opening
    /// control is Settled at once, so an older host never waits.
    Q_PROPERTY(bool controlMorph READ controlMorph WRITE setControlMorph NOTIFY controlMorphChanged)
    /// Where the open control is in that morph. New before the changed() that
    /// announces an opening or closing control; its own notice comes right
    /// after it, and is the only one for the steps between, so `levels` is
    /// not read again for them. Waiting only when a slice of a drawn pie or
    /// fan opened the control: that slice is the one `chosen` in the hidden
    /// level under it, and the control's place is `controlCenter`,
    /// `controlRadius` and `controlHubRadius`. Any other control (a reel as
    /// the root, or come back to from its submenu) is Settled.
    Q_PROPERTY(ControlState controlState READ controlState NOTIFY controlStateChanged)
    /// A button, finger or stroke is held on the pie (a press, or the summon's
    /// own). tick-tock-controls reads it to grab a pull slice (rule 2.14).
    Q_PROPERTY(bool held READ held NOTIFY changed)
    /// The rotating pull's ease back (setPullAngle(), endPull()): the factor
    /// on its PLACEHOLDER 360 ms, as PieView.motionScale is for the look's
    /// effects. Negative (the default): AnimationSpeed.controls; 0 snaps
    /// (reduced motion).
    Q_PROPERTY(qreal pullMotionScale READ pullMotionScale WRITE setPullMotionScale NOTIFY changed)
    /// The rotating pull drawn as a transform (fractional-scale and
    /// performance pass, 2026-12-13). Off by default: `levels` carries the
    /// turn in every slice's angles and is re-emitted on every move. On: the
    /// slices in `levels` keep their own angles (the level's `rotation` is 0)
    /// and the turn is `ringTurn` on level `ringTurnLevel` alone, notified by
    /// ringTurnChanged() without re-emitting `levels`, so a look turns the
    /// ring with one transform per frame (and keeps labels and icons upright
    /// by turning them back by the same angle). PieView turns it on for a
    /// look that declares `property bool turnsRingByTransform: true`.
    /// Everything that draws on the slices must then add `ringTurn` itself
    /// (tick-tock-controls' PullView). Hit testing is unchanged.
    Q_PROPERTY(bool ringTurnTransform READ ringTurnTransform WRITE setRingTurnTransform NOTIFY ringTurnTransformChanged)
    /// Degrees the ring of level `ringTurnLevel` is turned now (the pull's
    /// turn, or the ease back after it); 0 and -1 when nothing is turned.
    /// Valid in both modes; in the default mode `levels` already includes it.
    Q_PROPERTY(qreal ringTurn READ ringTurn NOTIFY ringTurnChanged)
    Q_PROPERTY(int ringTurnLevel READ ringTurnLevel NOTIFY ringTurnChanged)
    /// Whether a click on the hub of a pie that is not the home pie leads
    /// home: the hub reads "Home" under the pointer (hubAimed) and the click
    /// emits homeRequested. By default (unset, or after a reset) it is on
    /// exactly when something is connected to homeRequested, a QML
    /// `onHomeRequested` handler or a C++ connection, read at each summon; so
    /// a host that does not open home never offers it (audit LW-14). A host
    /// that opens home some other way sets it true; false hides it.
    Q_PROPERTY(bool homeEnabled READ homeEnabled WRITE setHomeEnabled RESET resetHomeEnabled NOTIFY changed)
    /// What a screen reader calls the pie ("Pie menu"), translated in the
    /// engine's catalogue; looks use it for their pane (audit PE-07).
    Q_PROPERTY(QString accessibleName READ accessibleName CONSTANT)
    /// Set just before a summon whose pie takes another's place in the same
    /// spot (home to a context pie, audit F-04): that summon opens in place,
    /// and the property goes back to false. The host closes the pie it
    /// replaces with swapOut() first, or the other process does.
    Q_PROPERTY(bool swapIn READ swapIn WRITE setSwapIn NOTIFY swapInChanged)
    /// The open pie was summoned in place (swapIn): a look shows it with no
    /// bloom, its slices unfolding from the hub, the disc and hub already
    /// there (motion studies, "Home and context swap in place").
    Q_PROPERTY(bool swappedIn READ swappedIn NOTIFY changed)
    /// The next summon is a rehearsal (docs/one-pie.md, "Exceptions"): the
    /// host opens the pie unseen so that it is created and drawn once before
    /// the person asks for it (home-search, at login). It never owns
    /// org.ticktock.ActivePie and never closes another pie, here or in
    /// another process; no other pie closes it either, so the host does.
    /// Read at each summon: changing it while a pie is open changes nothing
    /// for that pie. Off by default.
    Q_PROPERTY(bool rehearsal READ rehearsal WRITE setRehearsal NOTIFY rehearsalChanged)
    /// The open pie, or the last one that was, was summoned as a rehearsal.
    /// Set before the pie opens and kept through its closed() and its look's
    /// close motion, until the next summon. A rehearsal emits changed() and
    /// closed() as any pie does: a host that acts on them asks this first.
    /// PieView mutes the look while it is true.
    Q_PROPERTY(bool rehearsed READ rehearsed NOTIFY rehearsedChanged)
    /// Records what this pie draws dimmed, under its menu's id, for the Pies
    /// settings preview (dimmedSlices(), audit LW-40). On by default; a
    /// preview turns it off, so its own pie never replaces the live record.
    Q_PROPERTY(bool recordDims READ recordDims WRITE setRecordDims NOTIFY recordDimsChanged)
    /// The id System Settings knows this pie by (its descriptor,
    /// tick-tock/pies/<id>.json), where the menu's root id differs from it;
    /// empty: the root id. What the pie dims is recorded under it.
    Q_PROPERTY(QString pieId READ pieId WRITE setPieId NOTIFY pieIdChanged)

public:
    enum Mode { NodeChain, ChildRing };
    Q_ENUM(Mode)
    /// Swap: closed by swapOut(), another pie opens in its place (audit F-04).
    enum CloseReason { Chosen, Cancelled, Dismissed, Swap };
    Q_ENUM(CloseReason)
    /// NoControl; Waiting: chosen, not there to be seen yet; Ready: there, and
    /// taking the pie's place; Settled: as if it had always been there.
    enum ControlState { NoControl, Waiting, Ready, Settled };
    Q_ENUM(ControlState)
    enum Form { Full, EdgeFan, CornerFan, List, Reel, Control, Arc };
    Q_ENUM(Form)

    explicit PieController(QObject *parent = nullptr);
    ~PieController() override;

    // Every summon call takes an optional `zoomKey`: which pie this is,
    // for its remembered zoom (RememberedZoom, docs/zoom.md). Empty: the
    // controller's zoomKey, and when that is empty too, the menu root's id.

    /// For hosts in C++. `form` List: every level a list (rule 2.41; see
    /// ticktock::pieengine::SummonForm). Auto becomes List when the summon
    /// comes from a Shift+right-click (summonFormFor(), "Shift+right-click"
    /// below); Pie never does.
    void summon(const ticktock::pieengine::Menu &menu,
                QPointF at,
                Mode mode,
                bool isHome,
                bool buttonHeld = false,
                const QString &zoomKey = QString(),
                ticktock::pieengine::SummonForm form = ticktock::pieengine::SummonForm::Auto);

    /// Shift+right-click (rule 2.41 everywhere; the maintainer, 2026-12-10):
    /// every summon call takes a last, optional `form`. "auto" (or empty)
    /// opens the usual pies, or the classic list when the summon comes from a
    /// right-button press or its release with Shift held: the engine watches
    /// its process's pointer events and reads the button and the modifiers
    /// from the event itself, so a host that summons in that event's handler
    /// needs nothing more. "list" always opens the list, "pie" never does (an
    /// explicit form wins); anything else is refused with lastError. As a
    /// list, a fan or ring opens beside its apex or content.
    /// (docs/menu-model.md, "The List form".)

    /// For QML: a menu document (docs/menu-model.md). Returns false and sets
    /// lastError when the document is refused. `form`: see above; "list" is
    /// the whole menu as a themed list beside (x, y).
    Q_INVOKABLE bool summonJson(const QString &json,
                                qreal x,
                                qreal y,
                                Mode mode,
                                bool isHome,
                                bool buttonHeld = false,
                                const QString &zoomKey = QString(),
                                const QString &form = QString());

    /// For hosts in C++: a fan placed by the host (ticktock::pieengine::Anchor).
    void summonAnchored(const ticktock::pieengine::Menu &menu,
                        QPointF apex,
                        const ticktock::pieengine::Anchor &anchor,
                        Mode mode,
                        bool isHome,
                        bool buttonHeld = false,
                        const QString &zoomKey = QString(),
                        ticktock::pieengine::SummonForm form = ticktock::pieengine::SummonForm::Auto);

    /// For QML: a menu document opened as a fan with its apex at (x, y), in
    /// `form` (EdgeFan or CornerFan) starting at `spanStart` degrees clockwise
    /// from 12 o'clock. `hubless`: the host's widget takes the hub's place and
    /// the aimed name goes on a plate past the apex (rule 4.2); `deadRadius`
    /// is the dead zone around the apex at zoom 1 (negative: the hub radius).
    /// Pies opened from The Timepiece use it (rules 4.2, 4.13 to 4.15).
    /// `anchorRadius` (px, not scaled by the pie's zoom; negative: none): the
    /// host widget at the apex, such as the clock. It is then the dead zone,
    /// in place of `deadRadius`, and the slices reach in under it with no gap,
    /// from the apex (`slicesUnderAnchor`) or from its edge (Anchor::anchorRadius).
    /// `hostRect` (screen px; empty: none): the host's whole widget, such as
    /// the clock with its band; a submenu opened as a pie keeps its rim and
    /// overhang clear of it (Anchor::hostRect, audit LW-70).
    Q_INVOKABLE bool summonFanJson(const QString &json,
                                   qreal x,
                                   qreal y,
                                   Form form,
                                   qreal spanStart,
                                   bool hubless,
                                   qreal deadRadius,
                                   Mode mode,
                                   bool isHome,
                                   bool buttonHeld = false,
                                   const QString &zoomKey = QString(),
                                   qreal anchorRadius = -1,
                                   bool slicesUnderAnchor = true,
                                   const QRectF &hostRect = QRectF(),
                                   const QString &summonForm = QString());

    /// For QML: a menu document opened as a hollow ring (rule 2.32) around
    /// content that must stay in view, the rectangle (x, y, width, height):
    /// a thumbnail, a file icon, a text selection, a small widget (rule 2.39).
    /// The opening is the hub: nothing is aimed there and only the dot in the
    /// middle leads home. `plate`: the hub's text on a plate below the ring
    /// (plate p. 123); the level map then says `hubless`. See Anchor::hollow.
    Q_INVOKABLE bool summonRingJson(const QString &json,
                                    qreal x,
                                    qreal y,
                                    qreal width,
                                    qreal height,
                                    bool plate,
                                    Mode mode,
                                    bool isHome,
                                    bool buttonHeld = false,
                                    const QString &zoomKey = QString(),
                                    const QString &form = QString());

    Q_INVOKABLE void pointerMoved(qreal x, qreal y);
    Q_INVOKABLE void pointerPressed(qreal x, qreal y);
    Q_INVOKABLE void pointerReleased(qreal x, qreal y);
    /// The press ended with no release that chooses (a touch hold that became
    /// another gesture, a second finger): `held` becomes false and nothing is
    /// chosen, opened or closed. tick-tock-input's PieInputArea calls it
    /// where it sends no release (IN-2); controls forward it.
    Q_INVOKABLE void pointerCancelled();
    Q_INVOKABLE void step(int delta);
    Q_INVOKABLE void select();
    Q_INVOKABLE void back();
    Q_INVOKABLE void goHome();
    Q_INVOKABLE bool quickSelect(const QString &shortcut);
    /// The open control's size with separateControlZoom, else the pie's.
    Q_INVOKABLE void zoomBy(int notches);
    Q_INVOKABLE void dismiss();
    /// Closes the pie with CloseReason Swap: another pie, of this host or
    /// another, opens in its place now (home to a context pie, audit F-04).
    /// Nothing is chosen. The look folds the slices into the hub (90 ms) and
    /// keeps the disc; the host keeps the surface up until PieView's
    /// closeFinished, as for any close.
    Q_INVOKABLE void swapOut();
    /// Controls: choose item `index` of the newest level (a reel's pick).
    Q_INVOKABLE void chooseItem(int index);
    /// Controls: a control finished with a selection; the pie closes. Also
    /// the end of an action that stays (pendingPath): it worked. With
    /// `error`, translated text: it did not; the pie stays open and the hub
    /// says so (actionError). An error with no action under way does nothing.
    Q_INVOKABLE void done(const QString &error = QString());
    QStringList pendingPath() const;
    QString actionError() const;
    /// Controls, with controlMorph: the opening control can be seen now
    /// (Waiting to Ready). Nothing in any other state: the pie was closed, or
    /// Back came first.
    Q_INVOKABLE void controlReady();
    /// Controls, with controlMorph: the morph has run its course, or the
    /// person did something, which ends it at once (Waiting or Ready to
    /// Settled). Nothing in any other state. A morph nobody ends settles by
    /// itself after morphTimeoutMs, with a warning.
    Q_INVOKABLE void settleControl();
    /// PLACEHOLDER.
    static constexpr int morphTimeoutMs = 3000;
    /// Controls: pull slice `index` was pulled past the rim to its notch and
    /// let go (rule 2.14); its action runs and the pie closes. False for
    /// anything that is not an enabled pull slice of the newest level.
    Q_INVOKABLE bool confirmPull(int index);
    /// The rotating pull (decision 17 refined, the maintainer, 2026-12-10):
    /// tick-tock-controls calls it on every move once a pull on slice
    /// `index` engages, with the pointer's direction from the centre
    /// (degrees clockwise from 12). The newest level's ring turns so that
    /// slice points there; its hub does not. The level map's `rotation` and
    /// every slice's from, to, center, icon and preview positions and the
    /// level's spanStart carry the turn; the hub keys do not. False for
    /// anything that is not an enabled pull slice of a pie or fan.
    Q_INVOKABLE bool setPullAngle(int index, qreal angle);
    /// The pull ended (confirmed, cancelled, Esc, left, the pie changing
    /// under it): the ring turns back to its own angles, eased over a
    /// PLACEHOLDER 360 ms (pullMotionScale; snapped under reduced motion).
    /// Idempotent. On confirm call it before confirmPull.
    Q_INVOKABLE void endPull();
    bool ringTurnTransform() const
    {
        return m_ringTurnTransform;
    }
    void setRingTurnTransform(bool on);
    qreal ringTurn() const
    {
        return m_shownLevel >= 0 ? m_shownRotation : 0;
    }
    int ringTurnLevel() const
    {
        return m_shownLevel;
    }
    qreal pullMotionScale() const
    {
        return m_pullMotionScale;
    }
    void setPullMotionScale(qreal scale);
    /// A flip slice's bound value changed, or a radio group's current choice
    /// moved (a plain slice's `checked` mark, LW-38); `path` as in activated().
    Q_INVOKABLE bool setChecked(const QStringList &path, bool checked);
    /// A slice's description changed (a live value such as "56%"); `path` as
    /// in activated(), empty for the root. Shaped like setChecked: the open
    /// pie's slices and hub show it at once. False when no item has that path.
    /// `accessibleDescription` (optional): what a screen reader says instead,
    /// "" to say nothing. Leaving it out clears an earlier one, so a new live
    /// value is said as drawn.
    Q_INVOKABLE bool setDescription(const QStringList &path, const QString &description, const QVariant &accessibleDescription = QVariant());
    /// Dims (false) or undims (true) a slice of the open pie live, such as the
    /// Table's Resize while Lock in place is on; shaped like setChecked. False
    /// for an unknown path or an empty one (the root is no slice).
    Q_INVOKABLE bool setEnabled(const QStringList &path, bool enabled);
    /// Puts `json`, an item as in a menu's `items`, in the place of the open
    /// pie's slice at `path`: the same id and slot, everything else as it
    /// says, and the pie keeps its place, zoom and aim. While that slice is in
    /// use (its submenu or control is open, or it is being pulled) it waits
    /// until that ends; the newest one counts (docs/menu-model.md, "Changing
    /// one slice"). False: no pie is open, no slice has that path, or the item
    /// cannot be read or has another id (lastError says which).
    Q_INVOKABLE bool setItem(const QStringList &path, const QString &json);
    /// What the live pie `pieId` (its menu's root id) drew dimmed when it was
    /// last shown, in any process: the slices of the level at `submenuPath`
    /// (submenu ids from the root down; empty: the root), each id mapped to
    /// why (its description). Dimmed means disabled, or a control its host
    /// cannot run; gaps and slices only loading are not. Empty when that pie
    /// was never shown. For the Pies settings preview (audit LW-40), which
    /// sets recordDims to false.
    Q_INVOKABLE QVariantMap dimmedSlices(const QString &pieId, const QStringList &submenuPath = {}) const;
    bool rehearsal() const
    {
        return m_rehearsal;
    }
    void setRehearsal(bool rehearsal);
    bool rehearsed() const
    {
        return m_rehearsed;
    }
    bool recordDims() const
    {
        return m_recordDims;
    }
    void setRecordDims(bool record);
    QString pieId() const
    {
        return m_pieId;
    }
    void setPieId(const QString &id);
    /// For hosts that anchor their own fans (summonFanJson): the narrowest
    /// form that gives `count` slices at least metrics.minSliceArc each,
    /// CornerFan, EdgeFan or Full (audit LW-11). The Timepiece opens a half
    /// fan along its band where a corner quarter would cram the slices.
    Q_INVOKABLE Form fanFormFor(int count) const;
    /// "Back to <label>", translated: a screen reader's name for the Back
    /// slice and for an aimed Back (audit PE-07). Looks may call it.
    Q_INVOKABLE QString backTo(const QString &label) const;

    bool isOpen() const;
    bool listForm() const;
    bool isHome() const;
    Mode mode() const;
    void setMode(Mode mode);
    qreal zoom() const;
    bool separateControlZoom() const;
    void setSeparateControlZoom(bool separate);
    qreal controlZoom() const;
    QPointF controlCenter() const;
    qreal controlHubRadius() const;
    qreal controlRadius() const;
    QRectF controlRoom() const;
    void setControlRoom(const QRectF &room);
    QString controlZoomKey() const;
    QVariantMap metrics() const;
    bool rememberZoom() const;
    void setRememberZoom(bool remember);
    QString zoomKey() const;
    void setZoomKey(const QString &key);
    QString activeZoomKey() const;
    QString hubLabel() const;
    bool hubIsApp() const;
    QString hubDescription() const;
    QString hubAccessibleDescription() const;
    /// How to flip a switch, in the words of the input in use.
    QString flipHint() const;
    /// `line` with the aimed slice's shortcut after it (rule 2.34).
    QString withShortcut(const QString &line) const;
    /// The hub counts what is on: a pie of switches whose root has no line.
    bool countsSwitches() const;
    QString hubIcon() const;
    QString hubAppId() const;
    int aimedIndex() const;
    int refusedIndex() const;
    /// How long the hub says why (PLACEHOLDER: the study's 2.4 s).
    static constexpr int refusedMs = 2400;
    bool backAimed() const;
    bool hubAimed() const;
    QString input() const;
    void setInput(const QString &input);
    qreal minIconSize() const { return m_minIconSize; }
    void setMinIconSize(qreal size);
    qreal previewIconSize() const { return m_previewIconSize; }
    void setPreviewIconSize(qreal size);
    qreal perceivedScale() const;
    void setPerceivedScale(qreal scale);
    void resetPerceivedScale();
    qreal previewMargin() const
    {
        return 6 * perceivedScale();
    }
    QString backTarget() const;
    void setBackTarget(const QString &target);
    QVariantList levels() const;
    QRectF screen() const;
    qreal pixelsPerMillimetre() const;
    void setPixelsPerMillimetre(qreal pixelsPerMm);
    void resetPixelsPerMillimetre();
    bool homeEnabled() const;
    void setHomeEnabled(bool enabled);
    void resetHomeEnabled();
    void setScreen(const QRectF &screen);
    QString lastError() const;
    QPointF pointer() const;
    bool controlsAvailable() const;
    void setControlsAvailable(bool available);
    bool controlActive() const;
    bool controlMorph() const
    {
        return m_controlMorph;
    }
    void setControlMorph(bool morph);
    ControlState controlState() const
    {
        return m_controlState;
    }
    bool held() const;
    QString accessibleName() const;
    bool swapIn() const;
    void setSwapIn(bool swapIn);
    bool swappedIn() const;

    ticktock::pieengine::PieStateMachine &engine()
    {
        return m_engine;
    }

Q_SIGNALS:
    void changed();
    void ringTurnChanged();
    void ringTurnTransformChanged();
    void errorChanged();
    void recordDimsChanged();
    void rehearsalChanged();
    void rehearsedChanged();
    void pieIdChanged();
    void pointerChanged();
    void rememberZoomChanged();
    void separateControlZoomChanged();
    /// The open control was zoomed, opened or closed. A control's own zoom
    /// emits this and nothing else: no changed(), no new `levels`.
    void controlGeometryChanged();
    void controlRoomChanged();
    void controlMorphChanged();
    void controlStateChanged();
    void zoomKeyChanged();
    void swapInChanged();
    /// A leaf was chosen: its id path and its action.
    void activated(const QStringList &path, const QString &actionType, const QVariantMap &actionArgs);
    void closed(CloseReason reason);
    /// A dimmed slice of the newest level was chosen: nothing ran and the pie
    /// stays open (refusedIndex). After changed(), and again each time the
    /// same slice is chosen.
    void sliceRefused(int index);
    /// A deliberate click on the hub of a pie that is not the home pie.
    void homeRequested(qreal x, qreal y);
    /// The home pie's hub was clicked while it leads back (backTarget): the
    /// host reopens that context pie at (x, y), the hub. Nothing is chosen;
    /// the pie stays open until the reopened pie replaces it.
    void backRequested(qreal x, qreal y);
    /// A control or reel in the pie's place closed back to the pie (Back,
    /// rule 2.7): controlActive went false and the pie is open again, aimed
    /// at the slice. Looks re-bloom the restored level (docs/looks.md);
    /// tick-tock-controls folds its own view meanwhile.
    void restored();
    /// A flip slice flipped: its id path, new state, binding and action.
    void toggled(const QStringList &path, bool checked, const QString &binding, const QString &actionType, const QVariantMap &actionArgs);

private:
    ticktock::pieengine::PieStateMachine m_engine;
    QRectF m_screen{0, 0, 1920, 1080};
    QString m_input = QStringLiteral("mouse");
    qreal m_minIconSize = 24;
    qreal m_previewIconSize = 28;
    qreal m_perceivedScale = 0; // 0: read from the application font
    /// Set by the host; 0: read from the screen (updateDensity()).
    qreal m_hostPixelsPerMm = 0;
    /// Reads the density for m_screen into the engine.
    void updateDensity();
    QString m_lastError;
    QPointF m_pointer;
    bool m_wasControlActive = false;
    // The morph to a control (controlMorph, controlState).
    bool m_controlMorph = false;
    ControlState m_controlState = NoControl;
    QRectF m_wasRoom; ///< What controlRoomChanged() last told.
    void noteRoom();
    std::size_t m_wasLevels = 0; ///< How many levels were open at the last change.
    QTimer m_morphTimeout;
    QTimer m_refusedTime; ///< refusedMs after the last sliceRefused().
    static QString notAvailable();
    /// The state an engine change leads to: a control that opened or closed.
    ControlState stateAfterChange(bool controlNow) const;
    /// Sets it; returns whether it is new. The caller emits.
    bool enterState(ControlState state);
    // The rotating pull as drawn: the engine's turn while a pull is under
    // way, then eased back to 0 after endPull().
    void syncRotation();
    double shownRotation(std::size_t level) const;
    QVariantAnimation *m_rotateBack = nullptr;
    int m_shownLevel = -1;
    double m_shownRotation = 0;
    bool m_ringTurnTransform = false;
    // A move of a pull already under way, in transform mode: only the turn
    // changed, so only ringTurnChanged() is emitted.
    bool m_turnOnly = false;
    // `levels` built once per change, not once per read (cleared on changed()).
    mutable QVariantList m_levelsCache;
    mutable bool m_levelsCached = false;
    QVariantList buildLevels() const;
    // Every change goes through here: the cache is dropped before changed()
    // is emitted, since QML reads `levels` from its handlers before any
    // ordinary connection to changed() would run.
    void notifyChanged()
    {
        m_levelsCached = false;
        m_levelsCache.clear();
        Q_EMIT changed();
    }
    qreal m_pullMotionScale = -1;
    std::optional<bool> m_homeEnabled; ///< Set by the host; unset: homeRequested is connected.
    /// Passes homeEnabled() to the engine (at summon, and when it is set).
    void applyHomeEnabled();
    bool m_recordDims = true;
    bool m_rehearsal = false;
    bool m_rehearsed = false;
    /// At every summon: a real pie becomes the one open pie, a rehearsal
    /// does not (docs/one-pie.md).
    void takeTurn();
    QString m_pieId;
    /// Records what the pie draws dimmed (recordDims), after a summon or a
    /// live setEnabled().
    void noteDims();
    /// Puts the slices that waited for a pull in place, after this event.
    void settleItems();
    bool m_swapIn = false;
    bool m_swappedIn = false;
    /// Moves a pending swapIn onto the summon being made.
    void takeSwapIn();
    /// Reads a summon call's `form`; false (and lastError) for an unknown one.
    bool readForm(const QString &form, ticktock::pieengine::SummonForm &out);
    bool m_rememberZoom = true;
    QString m_zoomKey;
    QString m_activeZoomKey;
    bool m_watchingZoom = false;
    /// Follows the store: an open pie's or control's zoom changed elsewhere.
    void watchZoom();
    /// Picks the key for a summon and returns the zoom it starts at.
    qreal startZoom(const ticktock::pieengine::Menu &menu, const QString &requestedKey);
    void notePointer(qreal x, qreal y);
};
