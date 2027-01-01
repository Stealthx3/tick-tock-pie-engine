// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "piecontroller.h"
#include "dimmedslices.h"
#include "animationspeed.h"
#include "activepie.h"
#include "contextmenuguard.h"
#include "rememberedzoom.h"
#include "triggerwatch.h"

#include <algorithm>
#include <cmath>
#include <KLocalizedString>
#include <menuformat.h>

#include <QFont>
#include <QGuiApplication>
#include <QKeySequence>
#include <QMetaMethod>
#include <QScreen>
#include <QVariantAnimation>

#include <cmath>

using namespace ticktock::pieengine;

namespace
{
QString q(const std::string &s)
{
    return QString::fromStdString(s);
}
QStringList qlist(const std::vector<std::string> &v)
{
    QStringList out;
    for (const std::string &s : v) {
        out << q(s);
    }
    return out;
}
QVariantMap qmap(const std::map<std::string, std::string> &m)
{
    QVariantMap out;
    for (const auto &[k, v] : m) {
        out.insert(q(k), q(v));
    }
    return out;
}
QVariantMap controlMap(const MenuItem &item)
{
    return {{QStringLiteral("type"), q(controlTypeName(item.control.type))},
            {QStringLiteral("binding"), q(item.control.binding)},
            {QStringLiteral("args"), qmap(item.control.args)}};
}
ticktock::pieengine::Mode toCore(PieController::Mode m)
{
    return m == PieController::ChildRing ? ticktock::pieengine::Mode::ChildRing : ticktock::pieengine::Mode::NodeChain;
}

// What a control's zoom is remembered under (docs/zoom.md, "Controls"): what
// it is, not where it was opened from. Every reel is the one A to Z reel; the
// others are known by their binding, or by their type when they have none.
QString controlKey(const MenuItem &control)
{
    if (control.isSubmenu()) {
        return QStringLiteral("control/a-z-reel");
    }
    // A control with no binding (music follows whatever plays; the calendar has
    // none): its type.
    return QStringLiteral("control/") + QString::fromStdString(control.control.binding.empty() ? controlTypeName(control.control.type) : control.control.binding);
}
} // namespace

PieController::PieController(QObject *parent)
    : QObject(parent)
{
    ContextMenuGuard::install(); // already done when the plugin loaded; cheap
    TriggerWatch::ensureWatching(); // Shift+right-click: the list (rule 2.41)
    // A font change (size, forced DPI) changes perceivedScale: the bubble's
    // bar and size follow it while the pie runs.
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(gui, &QGuiApplication::fontChanged, this, [this] {
            if (m_perceivedScale <= 0) {
                notifyChanged();
            }
        });
    }
    m_refusedTime.setSingleShot(true);
    m_refusedTime.setInterval(refusedMs);
    connect(&m_refusedTime, &QTimer::timeout, this, [this] {
        m_engine.forgetRefused();
    });
    m_morphTimeout.setSingleShot(true);
    m_morphTimeout.setInterval(morphTimeoutMs);
    connect(&m_morphTimeout, &QTimer::timeout, this, [this] {
        qWarning("tick-tock-pie-engine: the control was not %s within %d ms; showing it without the morph", m_controlState == Waiting ? "ready" : "settled",
                 morphTimeoutMs);
        settleControl();
    });
    m_rotateBack = new QVariantAnimation(this);
    m_rotateBack->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_rotateBack, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_shownRotation = v.toDouble();
        Q_EMIT ringTurnChanged();
        if (!m_ringTurnTransform) {
            notifyChanged();
        }
    });
    connect(m_rotateBack, &QVariantAnimation::finished, this, [this] {
        m_shownLevel = -1;
        m_shownRotation = 0;
        Q_EMIT ringTurnChanged();
        if (!m_ringTurnTransform) {
            notifyChanged();
        }
    });
    Callbacks cb;
    cb.changed = [this] {
        const double turnBefore = ringTurn();
        const int levelBefore = m_shownLevel;
        syncRotation();
        if (turnBefore != ringTurn() || levelBefore != m_shownLevel) {
            Q_EMIT ringTurnChanged();
        }
        if (m_turnOnly) {
            return; // transform mode: the slices' own angles did not change
        }
        const bool controlNow = m_engine.isOpen() && m_engine.controlActive();
        const bool restoredNow = m_wasControlActive && !controlNow && m_engine.isOpen();
        const bool newState = enterState(stateAfterChange(controlNow));
        m_wasControlActive = controlNow;
        m_wasLevels = m_engine.isOpen() ? m_engine.levels().size() : 0;
        notifyChanged();
        if (newState) {
            Q_EMIT controlStateChanged();
        }
        if (restoredNow) {
            Q_EMIT restored();
        }
    };
    cb.controlGeometryChanged = [this] {
        Q_EMIT controlGeometryChanged();
        noteRoom(); // another control, or none: no room said for it yet
    };
    cb.controlZoomFor = [this](const MenuItem &control, std::optional<double> now) -> std::optional<double> {
        if (!m_rememberZoom) {
            return now; // as long as it is open, in memory only
        }
        watchZoom();
        const RememberedZoom *store = RememberedZoom::instance();
        const QString key = controlKey(control);
        return store->isSet(key) ? std::optional<double>(store->zoomFor(key)) : std::nullopt;
    };
    cb.activated = [this](const std::vector<std::string> &path, const MenuItem &item) {
        QStringList p;
        for (const std::string &s : path) {
            p << q(s);
        }
        QVariantMap args;
        for (const auto &[k, v] : item.action.args) {
            args.insert(q(k), q(v));
        }
        Q_EMIT activated(p, q(item.action.type), args);
    };
    cb.closed = [this](ticktock::pieengine::CloseReason r) {
        ActivePie::release(this);
        using R = ticktock::pieengine::CloseReason;
        Q_EMIT closed(r == R::Chosen ? Chosen : r == R::Cancelled ? Cancelled : r == R::Swap ? Swap : Dismissed);
    };
    cb.toggled = [this](const std::vector<std::string> &path, const MenuItem &item, bool checked) {
        Q_EMIT toggled(qlist(path), checked, q(item.control.binding), q(item.action.type), qmap(item.action.args));
    };
    cb.itemReplaced = [this] {
        noteDims();
    };
    cb.refused = [this](std::size_t slice) {
        m_refusedTime.start();
        Q_EMIT sliceRefused(int(slice));
    };
    cb.homeRequested = [this] {
        const Point c = m_engine.rootCenter();
        Q_EMIT homeRequested(c.x, c.y);
    };
    cb.backRequested = [this] {
        const Point c = m_engine.rootCenter();
        Q_EMIT backRequested(c.x, c.y);
    };
    m_engine.setCallbacks(std::move(cb));
}

PieController::~PieController()
{
    ActivePie::release(this);
}

void PieController::takeTurn()
{
    // Taken before the pie opens, so its look is muted for the opening too.
    const bool changed = m_rehearsed != m_rehearsal;
    m_rehearsed = m_rehearsal;
    if (changed) {
        Q_EMIT rehearsedChanged();
    }
    if (m_rehearsed) {
        // Nothing to give back unless this very pie was open for real. Its
        // close needs no case of its own: release() acts only for the pie
        // that holds the claim, whatever `rehearsal` says by then.
        ActivePie::release(this);
    } else {
        ActivePie::claim(this);
    }
}

void PieController::setRehearsal(bool rehearsal)
{
    if (m_rehearsal != rehearsal) {
        m_rehearsal = rehearsal;
        Q_EMIT rehearsalChanged();
    }
}

void PieController::summon(const Menu &menu, QPointF at, Mode mode, bool isHome, bool buttonHeld, const QString &zoomKey, SummonForm form)
{
    updateDensity();
    AnimationSpeed::instance()->reload(); // where no D-Bus carried a change
    const Rect screen{m_screen.x(), m_screen.y(), m_screen.width(), m_screen.height()};
    // One pie at a time (docs/one-pie.md): another pie of this process
    // closes before this one opens, so its closed() never follows our open.
    takeTurn();
    applyHomeEnabled();
    takeSwapIn();
    // Rule 2.41 everywhere: a Shift+right-click summon opens the list, unless
    // the host asked for a form (summonFormFor()).
    form = summonFormFor(form, TriggerWatch::current());
    // A finger rests nowhere: a touch-summoned pie moved to fit on screen
    // aims as before. Any other input's pointer rests at `at`, and nothing is
    // aimed until it moves (PieStateMachine::aimWaitsForMotion()).
    m_engine.setPointerRests(m_input != QLatin1String("touch"));
    m_engine.summon(menu, {at.x(), at.y()}, screen, toCore(mode), isHome, buttonHeld, startZoom(menu, zoomKey), std::nullopt, form);
    noteDims();
    notePointer(at.x(), at.y());
}

bool PieController::summonJson(const QString &json, qreal x, qreal y, Mode mode, bool isHome, bool buttonHeld, const QString &zoomKey, const QString &form)
{
    SummonForm summonForm = SummonForm::Auto;
    if (!readForm(form, summonForm)) {
        return false;
    }
    const MenuReadResult r = readMenu(json.toStdString());
    if (!r.menu) {
        m_lastError = q(r.errors.empty() ? std::string("unreadable menu") : r.errors.front());
        Q_EMIT errorChanged();
        return false;
    }
    summon(*r.menu, {x, y}, mode, isHome, buttonHeld, zoomKey, summonForm);
    return true;
}

bool PieController::readForm(const QString &form, SummonForm &out)
{
    if (form.isEmpty() || form == QLatin1String("auto")) {
        out = SummonForm::Auto;
    } else if (form == QLatin1String("list")) {
        out = SummonForm::List;
    } else if (form == QLatin1String("pie")) {
        out = SummonForm::Pie;
    } else {
        m_lastError = QStringLiteral("unknown form \"%1\": \"auto\", \"list\" or \"pie\"").arg(form);
        Q_EMIT errorChanged();
        return false;
    }
    return true;
}

void PieController::summonAnchored(const Menu &menu, QPointF apex, const Anchor &anchor, Mode mode, bool isHome, bool buttonHeld, const QString &zoomKey, SummonForm form)
{
    updateDensity();
    AnimationSpeed::instance()->reload(); // where no D-Bus carried a change
    const Rect screen{m_screen.x(), m_screen.y(), m_screen.width(), m_screen.height()};
    // One pie at a time (docs/one-pie.md): another pie of this process
    // closes before this one opens, so its closed() never follows our open.
    takeTurn();
    applyHomeEnabled();
    takeSwapIn();
    form = summonFormFor(form, TriggerWatch::current());
    if (form == SummonForm::List && anchor.hollow) {
        // A list beside the content it would have ringed, not over it
        // (interpretation): from the content's top right corner.
        apex = {anchor.target.x + anchor.target.width, anchor.target.y};
    }
    // As a list, the anchor is dropped: the list opens beside the apex.
    // A hollow ring moved off its content waits for the pointer's motion,
    // unless a finger summoned it (PieStateMachine::aimWaitsForMotion()).
    m_engine.setPointerRests(m_input != QLatin1String("touch"));
    m_engine.summon(menu, {apex.x(), apex.y()}, screen, toCore(mode), isHome, buttonHeld, startZoom(menu, zoomKey), anchor, form);
    noteDims();
}

bool PieController::summonFanJson(const QString &json,
                                  qreal x,
                                  qreal y,
                                  Form form,
                                  qreal spanStart,
                                  bool hubless,
                                  qreal deadRadius,
                                  Mode mode,
                                  bool isHome,
                                  bool buttonHeld,
                                  const QString &zoomKey,
                                  qreal anchorRadius,
                                  bool slicesUnderAnchor,
                                  const QRectF &hostRect,
                                  const QString &summonForm)
{
    SummonForm asked = SummonForm::Auto;
    if (!readForm(summonForm, asked)) {
        return false;
    }
    if (form != EdgeFan && form != CornerFan) {
        m_lastError = QStringLiteral("an anchored pie is an EdgeFan or a CornerFan");
        Q_EMIT errorChanged();
        return false;
    }
    const MenuReadResult r = readMenu(json.toStdString());
    if (!r.menu) {
        m_lastError = q(r.errors.empty() ? std::string("unreadable menu") : r.errors.front());
        Q_EMIT errorChanged();
        return false;
    }
    Anchor anchor;
    anchor.form = form == CornerFan ? PieForm::CornerFan : PieForm::EdgeFan;
    anchor.spanStart = spanStart;
    anchor.hubless = hubless;
    anchor.deadRadius = deadRadius;
    anchor.anchorRadius = anchorRadius;
    anchor.slicesUnderAnchor = slicesUnderAnchor;
    if (hostRect.isValid()) {
        anchor.hostRect = {hostRect.x(), hostRect.y(), hostRect.width(), hostRect.height()};
    }
    summonAnchored(*r.menu, {x, y}, anchor, mode, isHome, buttonHeld, zoomKey, asked);
    return true;
}

bool PieController::summonRingJson(const QString &json,
                                   qreal x,
                                   qreal y,
                                   qreal width,
                                   qreal height,
                                   bool plate,
                                   Mode mode,
                                   bool isHome,
                                   bool buttonHeld,
                                   const QString &zoomKey,
                                   const QString &form)
{
    SummonForm asked = SummonForm::Auto;
    if (!readForm(form, asked)) {
        return false;
    }
    const MenuReadResult r = readMenu(json.toStdString());
    if (!r.menu) {
        m_lastError = q(r.errors.empty() ? std::string("unreadable menu") : r.errors.front());
        Q_EMIT errorChanged();
        return false;
    }
    Anchor anchor;
    anchor.form = PieForm::Full;
    anchor.hollow = true;
    anchor.target = {x, y, width, height};
    anchor.hubless = plate;
    summonAnchored(*r.menu, {x + width / 2, y + height / 2}, anchor, mode, isHome, buttonHeld, zoomKey, asked);
    return true;
}

void PieController::pointerMoved(qreal x, qreal y)
{
    notePointer(x, y);
    m_engine.pointerMoved({x, y});
}
void PieController::pointerPressed(qreal x, qreal y)
{
    notePointer(x, y);
    m_engine.pointerPressed({x, y});
}
void PieController::pointerReleased(qreal x, qreal y)
{
    notePointer(x, y);
    m_engine.pointerReleased({x, y});
    settleItems();
}
void PieController::pointerCancelled()
{
    m_engine.pointerCancelled();
    settleItems();
}
void PieController::step(int delta)
{
    m_engine.step(delta);
}
void PieController::select()
{
    m_engine.select();
}
void PieController::back()
{
    m_engine.back();
}
void PieController::goHome()
{
    m_engine.home();
}
bool PieController::quickSelect(const QString &shortcut)
{
    return m_engine.quickSelect(shortcut.toStdString());
}
void PieController::zoomBy(int notches)
{
    const bool control = m_engine.separateControlZoom() && m_engine.controlActive();
    const double before = control ? m_engine.controlZoom() : 0;
    m_engine.zoomBy(notches);
    if (!m_rememberZoom || !m_engine.isOpen()) {
        return;
    }
    if (!control) {
        RememberedZoom::instance()->setZoomSoon(m_activeZoomKey, m_engine.zoom());
    } else if (m_engine.controlZoom() != before) { // at a limit nothing is stored
        RememberedZoom::instance()->setZoomSoon(controlZoomKey(), m_engine.controlZoom());
    }
}

bool PieController::separateControlZoom() const
{
    return m_engine.separateControlZoom();
}

void PieController::setSeparateControlZoom(bool separate)
{
    if (separate != m_engine.separateControlZoom()) {
        m_engine.setSeparateControlZoom(separate);
        Q_EMIT separateControlZoomChanged();
    }
}

qreal PieController::controlZoom() const
{
    return m_engine.controlZoom();
}

QPointF PieController::controlCenter() const
{
    if (!m_engine.controlActive()) {
        return {};
    }
    const Point c = m_engine.controlGeometry().center;
    return {c.x - m_screen.x(), c.y - m_screen.y()};
}

qreal PieController::controlHubRadius() const
{
    return m_engine.controlActive() ? m_engine.controlGeometry().hubRadius : 0;
}

qreal PieController::controlRadius() const
{
    return m_engine.controlActive() ? m_engine.controlGeometry().radius : 0;
}

QRectF PieController::controlRoom() const
{
    const auto room = m_engine.controlRoom();
    return room ? QRectF(QPointF(-room->left, -room->top), QPointF(room->right, room->bottom)) : QRectF();
}

void PieController::setControlRoom(const QRectF &room)
{
    m_engine.setControlRoom(room.isEmpty() ? std::nullopt : std::optional(ticktock::pieengine::Room{-room.left(), -room.top(), room.right(), room.bottom()}));
    noteRoom();
}

void PieController::noteRoom()
{
    if (const QRectF now = controlRoom(); now != m_wasRoom) {
        m_wasRoom = now;
        Q_EMIT controlRoomChanged();
    }
}

QString PieController::controlZoomKey() const
{
    const MenuItem *control = m_engine.openControl();
    return control ? controlKey(*control) : QString();
}

void PieController::watchZoom()
{
    if (m_watchingZoom) {
        return;
    }
    m_watchingZoom = true;
    // The open pie's or control's zoom changed elsewhere (another process,
    // the settings page, a reset): apply it live. Our own zoomBy comes back
    // here with the size it already has.
    connect(RememberedZoom::instance(), &RememberedZoom::zoomChanged, this, [this](const QString &key) {
        if (!m_rememberZoom || !m_engine.isOpen()) {
            return;
        }
        const RememberedZoom *store = RememberedZoom::instance();
        if (key == m_activeZoomKey) {
            m_engine.setZoom(store->zoomFor(key));
        }
        if (m_engine.separateControlZoom() && m_engine.controlActive() && key == controlZoomKey()) {
            m_engine.setControlZoom(store->isSet(key) ? std::optional<double>(store->zoomFor(key)) : std::nullopt);
        }
    });
}

qreal PieController::startZoom(const Menu &menu, const QString &requestedKey)
{
    if (!m_rememberZoom) {
        m_activeZoomKey.clear();
        // Not remembering: a summon over an open pie (home and context
        // swapping in place) keeps its size; a fresh one starts at 1.
        return m_engine.isOpen() ? m_engine.zoom() : 1.0;
    }
    m_activeZoomKey = !requestedKey.isEmpty() ? requestedKey : !m_zoomKey.isEmpty() ? m_zoomKey : q(menu.root.id);
    RememberedZoom *store = RememberedZoom::instance();
    watchZoom();
    store->reload();
    return store->zoomFor(m_activeZoomKey);
}

bool PieController::rememberZoom() const
{
    return m_rememberZoom;
}
QString PieController::zoomKey() const
{
    return m_zoomKey;
}
void PieController::setZoomKey(const QString &key)
{
    if (key != m_zoomKey) {
        m_zoomKey = key;
        Q_EMIT zoomKeyChanged();
    }
}
QString PieController::activeZoomKey() const
{
    return m_engine.isOpen() ? m_activeZoomKey : QString();
}

void PieController::setRememberZoom(bool remember)
{
    if (remember != m_rememberZoom) {
        m_rememberZoom = remember;
        Q_EMIT rememberZoomChanged();
    }
}
void PieController::swapOut()
{
    m_engine.swapOut();
}

bool PieController::swapIn() const
{
    return m_swapIn;
}

void PieController::setSwapIn(bool swapIn)
{
    if (swapIn != m_swapIn) {
        m_swapIn = swapIn;
        Q_EMIT swapInChanged();
    }
}

bool PieController::swappedIn() const
{
    return m_engine.isOpen() && m_swappedIn;
}

void PieController::takeSwapIn()
{
    m_swappedIn = m_swapIn;
    setSwapIn(false);
}

void PieController::dismiss()
{
    m_engine.dismiss();
}

bool PieController::listForm() const
{
    return m_engine.isOpen() && m_engine.summonForm() == SummonForm::List;
}

bool PieController::isOpen() const
{
    return m_engine.isOpen();
}
bool PieController::isHome() const
{
    return m_engine.isHome();
}
PieController::Mode PieController::mode() const
{
    return m_engine.mode() == ticktock::pieengine::Mode::ChildRing ? ChildRing : NodeChain;
}
void PieController::setMode(Mode mode)
{
    m_engine.setMode(toCore(mode));
}
qreal PieController::zoom() const
{
    return m_engine.zoom();
}
QVariantMap PieController::metrics() const
{
    const Metrics &m = m_engine.metrics();
    return {{QStringLiteral("hubRadius"), m.hubRadius},
            {QStringLiteral("radius"), m.radius},
            {QStringLiteral("ringWidth"), m.ringWidth},
            {QStringLiteral("nodeRadius"), m.nodeRadius},
            {QStringLiteral("commitDistanceMm"), m.commitDistanceMm},
            // Kept for hosts written before it became physical: pixels at
            // the screen's density when the map is read.
            {QStringLiteral("commitDistance"), m.commitDistancePx()},
            {QStringLiteral("listRowHeight"), m.listRowHeight},
            {QStringLiteral("listWidth"), m.listWidth},
            {QStringLiteral("listHeaderHeight"), m.listHeaderHeight},
            {QStringLiteral("listSeparatorHeight"), m.listSeparatorHeight},
            {QStringLiteral("hollowGap"), m.hollowGap},
            {QStringLiteral("homeDotRadius"), m.homeDotRadius},
            {QStringLiteral("zoomStep"), m.zoomStep},
            {QStringLiteral("minSliceArc"), m.minSliceArc},
            {QStringLiteral("minZoom"), m.minZoom},
            {QStringLiteral("maxZoom"), m.maxZoom}};
}
namespace
{
bool isPull(const MenuItem *item)
{
    return item && item->control.type == ControlType::Pull;
}
} // namespace

bool PieController::hubIsApp() const
{
    const MenuItem *aimed = m_engine.aimedItem();
    return aimed && aimed->kind == "app";
}

QString PieController::hubLabel() const
{
    if (!m_engine.actionError().empty()) {
        return q(m_engine.hubLabel()); // what did not work
    }
    // A pull past the rim under way (plate ctl-pull): the hub names what it
    // acts on, the pie's own name, with "release early to cancel" below.
    if (isPull(m_engine.aimedItem()) && m_engine.held() && !m_engine.levels().empty()) {
        return q(m_engine.levels().back().item->label);
    }
    // A pie of switches at rest (plate ctl-toggles): the hub counts what is
    // on, "3 on" (artbook p. 42; wording decided 2026-12-01).
    if (!m_engine.aimedItem() && !m_engine.refusedItem() && !m_engine.hubAimed() && countsSwitches()) {
        const int on = int(m_engine.checkedCount());
        return i18ncp("@label the hub of a pie of switches: how many of them are on", "%1 on", "%1 on", on);
    }
    if (m_engine.hubAimed() && !m_engine.hubLeadsBack()) {
        return i18nc("@label the hub while the pointer is over it: selecting it opens the home pie", "Home");
    }
    return q(m_engine.hubLabel());
}
bool PieController::hubAimed() const
{
    return m_engine.hubAimed();
}
QString PieController::input() const
{
    return m_input;
}
void PieController::setInput(const QString &input)
{
    static const QStringList known = {QStringLiteral("mouse"), QStringLiteral("touchpad"), QStringLiteral("touch"),
                                      QStringLiteral("pen"), QStringLiteral("keyboard"), QStringLiteral("controller")};
    const QString in = known.contains(input) ? input : QStringLiteral("mouse");
    if (in != m_input) {
        m_input = in;
        // Rings that the keyboard opens keep the size and place they always
        // had (docs/decisions.md, 2026-12-31).
        m_engine.setRingsKeepOnScreen(in == QLatin1String("touch") || in == QLatin1String("touchpad") || in == QLatin1String("controller"));
        notifyChanged();
    }
}
void PieController::setMinIconSize(qreal size)
{
    if (size > 0 && size != m_minIconSize) {
        m_minIconSize = size;
        notifyChanged();
    }
}

void PieController::setPreviewIconSize(qreal size)
{
    if (size > 0 && size != m_previewIconSize) {
        m_previewIconSize = size;
        notifyChanged();
    }
}

qreal PieController::perceivedScale() const
{
    if (m_perceivedScale > 0) {
        return m_perceivedScale;
    }
    // The application font against the reference, 10 pt at 96 DPI: a bigger
    // font, or a forced font DPI, makes text larger while icons stay their
    // logical size, so the bubble's bar grows with it. Never below 1.
    constexpr qreal reference = 10.0 * 96.0 / 72.0;
    // qGuiApp is a static_cast, set under a plain QCoreApplication too.
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        return 1.0; // no GUI (a headless host or test): no fonts to measure
    }
    // The size the user set, not the font that matched it (a system with no
    // fonts, such as CI's container, matches none at that size): a pixel
    // size as given, or the point size at the screen's logical DPI, which
    // is where a forced font DPI reaches Qt.
    const QFont font = QGuiApplication::font();
    qreal px = font.pixelSize() > 0 ? qreal(font.pixelSize()) : 0;
    if (px <= 0 && font.pointSizeF() > 0) {
        const QScreen *screen = QGuiApplication::primaryScreen();
        const qreal dpi = screen && screen->logicalDotsPerInch() > 0 ? screen->logicalDotsPerInch() : 96.0;
        px = font.pointSizeF() * dpi / 72.0;
    }
    return px > 0 ? std::clamp(px / reference, 1.0, 3.0) : 1.0;
}

void PieController::setPerceivedScale(qreal scale)
{
    if (!std::isfinite(scale) || scale < 0) {
        return;
    }
    if (scale != m_perceivedScale) {
        m_perceivedScale = scale;
        notifyChanged();
    }
}

void PieController::resetPerceivedScale()
{
    setPerceivedScale(0);
}

QString PieController::backTarget() const
{
    return q(m_engine.backTarget());
}
void PieController::setBackTarget(const QString &target)
{
    m_engine.setBackTarget(target.toStdString());
}
QString PieController::hubDescription() const
{
    if (!m_engine.actionError().empty()) {
        return actionError();
    }
    if (const MenuItem *refused = m_engine.refusedItem()) {
        return refused->description.empty() ? notAvailable() : q(refused->description);
    }
    if (m_engine.hubLeadsBack() && !m_engine.aimedItem()) {
        // The way back to what the home pie was opened from (plate hub-home).
        return i18nc("@info the home pie's hub: the way back to what it was opened from", "← %1", backTarget());
    }
    if (m_engine.hubAimed()) {
        return {};
    }
    if (isPull(m_engine.aimedItem()) && m_engine.held()) {
        return i18nc("@info the hub during a pull past the rim (a destructive action)", "Release early to cancel");
    }
    // A pie of switches at rest: the count is the hub's name ("3 on"), and
    // the line below says how to flip one, in the words of the input in use
    // (plate ctl-toggles; the maintainer, 2026-12-04). A mixed pie counts
    // nothing; there the hint shows while a switch is aimed (the Table's
    // walk), unless the switch has a line of its own.
    if (!m_engine.aimedItem() && countsSwitches()) {
        return flipHint();
    }
    if (const MenuItem *aimed = m_engine.aimedItem(); aimed && aimed->isFlip() && aimed->description.empty()) {
        return flipHint();
    }
    return withShortcut(q(m_engine.hubDescription()));
}
QString PieController::withShortcut(const QString &line) const
{
    // Shortcuts are taught, not listed (rule 2.34): the aimed slice's shows in
    // the hub, under its name, as the person's keyboard calls its keys.
    const MenuItem *aimed = m_engine.aimedItem();
    if (!aimed || aimed->shortcut.empty() || !m_engine.actionError().empty()) {
        return line;
    }
    const QString keys = QKeySequence(q(aimed->shortcut), QKeySequence::PortableText).toString(QKeySequence::NativeText);
    if (keys.isEmpty()) {
        return line;
    }
    return line.isEmpty() ? keys : line + QStringLiteral(" · ") + keys;
}
QString PieController::notAvailable()
{
    // PLACEHOLDER words (motion study "A slice that can't be used says why").
    return i18nc("@info the hub, for a dimmed slice that was chosen and gives no reason of its own", "Not available right now");
}
bool PieController::countsSwitches() const
{
    // A pie made only of switches counts what is on, "3 on" (plate
    // ctl-toggles), unless its root names a status of its own: a titled hub
    // keeps its title and line (rule 4.14, a tray app's pie).
    if (!m_engine.onlyFlipSlices() || m_engine.controlActive() || m_engine.levels().empty()) {
        return false;
    }
    return m_engine.levels().back().item->description.empty();
}
QString PieController::flipHint() const
{
    if (m_input == QLatin1String("touch") || m_input == QLatin1String("pen")) {
        return i18nc("@info the hub of a pie of switches, on a touch screen or with a pen", "Tap to flip");
    }
    if (m_input == QLatin1String("keyboard")) {
        return i18nc("@info the hub of a pie of switches, with the keyboard", "Press Enter to flip");
    }
    if (m_input == QLatin1String("controller")) {
        return i18nc("@info the hub of a pie of switches, with a game controller", "Press A to flip");
    }
    return i18nc("@info the hub of a pie of switches, with a mouse or touchpad", "Click to flip");
}
QString PieController::hubAccessibleDescription() const
{
    if (!m_engine.actionError().empty()) {
        return actionError();
    }
    if (const MenuItem *refused = m_engine.refusedItem()) {
        const std::string &why = refused->spokenDescription();
        return why.empty() ? notAvailable()
                           : i18nc("@info spoken: a dimmed slice that was chosen, and why it cannot be used", "Not available: %1", q(why));
    }
    if (m_engine.hubLeadsBack() && !m_engine.aimedItem()) {
        return i18nc("@info spoken: the home pie's hub leads back to what it was opened from", "Back to %1", backTarget());
    }
    if (m_engine.hubAimed()) {
        return {};
    }
    const MenuItem *aimed = m_engine.aimedItem();
    if ((isPull(aimed) && m_engine.held()) || (!aimed && countsSwitches())
        || (aimed && aimed->isFlip() && aimed->description.empty() && !aimed->accessibleDescription)) {
        return hubDescription(); // as drawn
    }
    return withShortcut(q(m_engine.hubSpokenDescription()));
}
QString PieController::hubIcon() const
{
    if (m_engine.hubAimed()) {
        return m_engine.hubLeadsBack() ? QStringLiteral("go-previous") : QStringLiteral("go-home");
    }
    const MenuItem *item = m_engine.aimedItem();
    return item ? q(item->icon) : QString();
}
QString PieController::hubAppId() const
{
    if (m_engine.hubAimed()) {
        return {};
    }
    const MenuItem *item = m_engine.aimedItem();
    return item ? q(item->appId) : QString();
}
bool PieController::backAimed() const
{
    return m_engine.backAimed();
}
int PieController::refusedIndex() const
{
    return m_engine.refused() ? int(*m_engine.refused()) : -1;
}
int PieController::aimedIndex() const
{
    return m_engine.aimed() ? int(*m_engine.aimed()) : -1;
}
QRectF PieController::screen() const
{
    return m_screen;
}
void PieController::setScreen(const QRectF &screen)
{
    if (screen != m_screen) {
        m_screen = screen;
        updateDensity();
        Q_EMIT controlGeometryChanged(); // controlCenter counts from the screen's corner
        notifyChanged();
    }
}
qreal PieController::pixelsPerMillimetre() const
{
    return m_engine.metrics().pixelsPerMm;
}
void PieController::setPixelsPerMillimetre(qreal pixelsPerMm)
{
    m_hostPixelsPerMm = std::isfinite(pixelsPerMm) && pixelsPerMm > 0 ? pixelsPerMm : 0;
    updateDensity();
    notifyChanged();
}
void PieController::resetPixelsPerMillimetre()
{
    setPixelsPerMillimetre(0);
}
void PieController::updateDensity()
{
    qreal density = m_hostPixelsPerMm;
    if (density <= 0) {
        // The QScreen showing `screen`: the one with that geometry, else one
        // of that size (a host may give the screen in surface coordinates),
        // else the primary screen.
        QScreen *found = nullptr;
        const bool gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance());
        const auto screens = gui ? QGuiApplication::screens() : QList<QScreen *>();
        for (QScreen *s : screens) {
            if (QRectF(s->geometry()) == m_screen) {
                found = s;
                break;
            }
        }
        for (QScreen *s : screens) {
            if (!found && QSizeF(s->geometry().size()) == m_screen.size()) {
                found = s;
            }
        }
        if (!found && gui) {
            found = QGuiApplication::primaryScreen();
        }
        // Logical pixels over millimetres; 96 DPI where the size is unknown
        // (virtual and offscreen screens report none).
        const qreal mm = found ? found->physicalSize().width() : 0;
        density = found && mm > 0 ? found->geometry().width() / mm : 96.0 / 25.4;
    }
    m_engine.setPixelsPerMillimetre(density);
}
QPointF PieController::pointer() const
{
    return m_pointer;
}
void PieController::notePointer(qreal x, qreal y)
{
    // A position that is not a number never reaches a look's aim hand (the
    // engine ignores it too).
    if (!qIsFinite(x) || !qIsFinite(y)) {
        return;
    }
    const QPointF p(x - m_screen.x(), y - m_screen.y());
    if (p != m_pointer) {
        m_pointer = p;
        Q_EMIT pointerChanged();
    }
}
PieController::Form PieController::fanFormFor(int count) const
{
    switch (ticktock::pieengine::fanFormFor(std::size_t(std::max(0, count)), m_engine.metrics())) {
    case PieForm::CornerFan:
        return CornerFan;
    case PieForm::EdgeFan:
        return EdgeFan;
    default:
        return Full;
    }
}

QString PieController::lastError() const
{
    return m_lastError;
}

bool PieController::controlsAvailable() const
{
    return m_engine.controlsAvailable();
}

void PieController::setControlsAvailable(bool available)
{
    if (available != m_engine.controlsAvailable()) {
        m_engine.setControlsAvailable(available);
        notifyChanged();
    }
}

QString PieController::accessibleName() const
{
    return i18nc("@info:whatsthis what a screen reader calls the pie", "Pie menu");
}

QString PieController::backTo(const QString &label) const
{
    return i18nc("@info:whatsthis a screen reader's name for the Back slice; %1 is the level it goes back to", "Back to %1", label);
}

bool PieController::homeEnabled() const
{
    return m_homeEnabled.value_or(isSignalConnected(QMetaMethod::fromSignal(&PieController::homeRequested)));
}

void PieController::setHomeEnabled(bool enabled)
{
    if (m_homeEnabled != enabled) {
        m_homeEnabled = enabled;
        applyHomeEnabled();
        notifyChanged();
    }
}

void PieController::resetHomeEnabled()
{
    if (m_homeEnabled) {
        m_homeEnabled.reset();
        applyHomeEnabled();
        notifyChanged();
    }
}

void PieController::applyHomeEnabled()
{
    m_engine.setHomeAvailable(homeEnabled());
}

bool PieController::controlActive() const
{
    return m_engine.controlActive();
}

void PieController::setControlMorph(bool morph)
{
    if (morph == m_controlMorph) {
        return;
    }
    m_controlMorph = morph;
    Q_EMIT controlMorphChanged();
    if (!morph) {
        settleControl(); // nobody is left to say so
    }
}

PieController::ControlState PieController::stateAfterChange(bool controlNow) const
{
    if (!controlNow) {
        return NoControl;
    }
    const auto &levels = m_engine.levels();
    if (m_wasControlActive && levels.size() == m_wasLevels) {
        return m_controlState; // the same control: it was used, zoomed, aimed
    }
    if (!m_controlMorph || levels.size() < 2 || levels.size() <= m_wasLevels) {
        return Settled; // the root, or gone back to
    }
    const Level &from = levels[levels.size() - 2];
    const bool drawn = !from.inPlace && from.geometry.form != PieForm::List;
    return drawn && sliceFor(from.geometry, levels.back().chosenFromParent) ? Waiting : Settled;
}

bool PieController::enterState(ControlState state)
{
    if (state == m_controlState) {
        return false;
    }
    m_controlState = state;
    if (state == Waiting) {
        m_morphTimeout.start();
    } else if (state != Ready) {
        m_morphTimeout.stop();
    }
    return true;
}

void PieController::controlReady()
{
    if (m_controlState == Waiting && enterState(Ready)) {
        Q_EMIT controlStateChanged();
    }
}

void PieController::settleControl()
{
    if ((m_controlState == Waiting || m_controlState == Ready) && enterState(Settled)) {
        Q_EMIT controlStateChanged();
    }
}

void PieController::chooseItem(int index)
{
    if (index >= 0) {
        m_engine.chooseItem(std::size_t(index));
    }
}

bool PieController::held() const
{
    return m_engine.held();
}

bool PieController::confirmPull(int index)
{
    return index >= 0 && m_engine.confirmPull(std::size_t(index));
}

bool PieController::setPullAngle(int index, qreal angle)
{
    if (index < 0) {
        return false;
    }
    // A move of a pull already turning: in transform mode nothing but the
    // turn changes, so `levels` is not re-emitted (one transform per frame).
    // The first move of a pull still emits changed() (the hub's pull line).
    m_turnOnly = m_ringTurnTransform && m_shownLevel >= 0 && m_rotateBack->state() != QAbstractAnimation::Running
        && m_shownLevel + 1 == int(m_engine.levels().size());
    const bool turned = m_engine.setPullAngle(std::size_t(index), angle);
    m_turnOnly = false;
    return turned;
}

void PieController::setRingTurnTransform(bool on)
{
    if (on == m_ringTurnTransform) {
        return;
    }
    m_ringTurnTransform = on;
    Q_EMIT ringTurnTransformChanged();
    notifyChanged(); // the slices' angles in `levels` change meaning
}

void PieController::endPull()
{
    m_engine.endPull();
    settleItems();
}

void PieController::settleItems()
{
    // Not now: a confirmPull() follows an endPull() or a release at once, and
    // runs the slice the person pulled.
    if (m_engine.itemsWaiting()) {
        QMetaObject::invokeMethod(this, [this] { m_engine.settleItems(); }, Qt::QueuedConnection);
    }
}

void PieController::setPullMotionScale(qreal scale)
{
    if (!std::isfinite(scale) || scale == m_pullMotionScale) {
        return;
    }
    m_pullMotionScale = scale;
    notifyChanged();
}

void PieController::syncRotation()
{
    const auto &levels = m_engine.levels();
    const auto reset = [this] {
        m_rotateBack->stop();
        m_shownLevel = -1;
        m_shownRotation = 0;
    };
    if (!m_engine.isOpen()) {
        reset();
        return;
    }
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (levels[i].rotation != 0) {
            // A pull under way: drawn exactly where the engine turned it, every move.
            m_rotateBack->stop();
            m_shownLevel = int(i);
            m_shownRotation = levels[i].rotation;
            return;
        }
    }
    if (m_shownLevel < 0 || std::size_t(m_shownLevel) >= levels.size()) {
        reset();
        return;
    }
    if (m_shownRotation == 0 || m_rotateBack->state() == QAbstractAnimation::Running) {
        return;
    }
    // The pull ended: ease the ring back (PLACEHOLDER 360 ms, controls'
    // spring-back, so the ring and the stretch settle together).
    const double factor = m_pullMotionScale >= 0 ? m_pullMotionScale : AnimationSpeed::instance()->controls();
    if (factor <= 0) {
        reset(); // reduced motion: snap
        return;
    }
    m_rotateBack->setStartValue(m_shownRotation);
    m_rotateBack->setEndValue(0.0);
    m_rotateBack->setDuration(std::max(1, int(360 * factor)));
    m_rotateBack->start();
}

double PieController::shownRotation(std::size_t level) const
{
    if (m_shownLevel >= 0 && std::size_t(m_shownLevel) == level) {
        return m_shownRotation;
    }
    const auto &levels = m_engine.levels();
    return level < levels.size() ? levels[level].rotation : 0;
}

void PieController::done(const QString &error)
{
    m_engine.done(error.toStdString());
}

QStringList PieController::pendingPath() const
{
    return qlist(m_engine.pending());
}

QString PieController::actionError() const
{
    return q(m_engine.actionError());
}

bool PieController::setItem(const QStringList &path, const QString &json)
{
    std::vector<std::string> p;
    for (const QString &s : path) {
        p.push_back(s.toStdString());
    }
    const std::string name = path.join(QLatin1Char('/')).toStdString();
    const auto r = ticktock::pieengine::readMenuItem(json.toStdString(), name);
    std::string error = r.errors.empty() ? std::string() : r.errors.front();
    if (r.item && m_engine.setItem(p, *r.item)) {
        return true;
    }
    if (error.empty()) {
        error = !m_engine.isOpen() ? "no pie is open" : !path.isEmpty() && r.item && r.item->id != p.back() ? name + ": the item has another id, \"" + r.item->id + "\""
                                                                                                           : "no slice \"" + name + "\" in the open pie";
    }
    m_lastError = q(error);
    Q_EMIT errorChanged();
    return false;
}

bool PieController::setChecked(const QStringList &path, bool checked)
{
    std::vector<std::string> p;
    for (const QString &s : path) {
        p.push_back(s.toStdString());
    }
    return m_engine.setChecked(p, checked);
}

bool PieController::setDescription(const QStringList &path, const QString &description, const QVariant &accessibleDescription)
{
    std::vector<std::string> p;
    for (const QString &s : path) {
        p.push_back(s.toStdString());
    }
    std::optional<std::string> spoken;
    if (accessibleDescription.isValid() && !accessibleDescription.isNull()) {
        spoken = accessibleDescription.toString().toStdString();
    }
    return m_engine.setDescription(p, description.toStdString(), spoken);
}

bool PieController::setEnabled(const QStringList &path, bool enabled)
{
    std::vector<std::string> p;
    for (const QString &s : path) {
        p.push_back(s.toStdString());
    }
    if (!m_engine.setEnabled(p, enabled)) {
        return false;
    }
    noteDims();
    return true;
}

void PieController::noteDims()
{
    if (m_recordDims && !m_rehearsed) { // a rehearsal was never shown
        DimmedSlices::record(!m_pieId.isEmpty() ? m_pieId : QString::fromStdString(m_engine.menuId()), m_engine.dimmedLevels());
    }
}

QVariantMap PieController::dimmedSlices(const QString &pieId, const QStringList &submenuPath) const
{
    return DimmedSlices::read(pieId, submenuPath);
}

void PieController::setPieId(const QString &id)
{
    if (m_pieId != id) {
        m_pieId = id;
        Q_EMIT pieIdChanged();
    }
}

void PieController::setRecordDims(bool record)
{
    if (m_recordDims != record) {
        m_recordDims = record;
        Q_EMIT recordDimsChanged();
    }
}

namespace
{
// Where the hub's text goes: the hub's centre, but in an edge or corner fan
// half the hub's radius from the apex along the fan's centre line, so it
// sits in the half of the hub that is on screen and clear of what covers
// the fan's base, such as The Timepiece (plates ct-status, ct-trayapps).
// PLACEHOLDER distance.
// A slice's icon box (geometry.h); none in a list, whose rows hold their own.
IconBox iconBoxOf(const PieGeometry &g, const SliceGeometry &s)
{
    return g.form == PieForm::List ? IconBox{} : iconBox(g, s);
}

// Where a too-small icon's magnified preview goes (decided 2026-12-04): a
// pill of side `pill` just past the rim on the slice's centre line, moved
// inward as far as it must to stay wholly on screen.
Point previewAt(const PieGeometry &g, const SliceGeometry &s, double pill, double gap, const QRectF &screen)
{
    Point p = pointAt(g.center, s.center, g.radius + gap + pill / 2);
    const double half = pill / 2;
    p.x = std::clamp(p.x, screen.left() + half, std::max(screen.left() + half, screen.right() - half));
    p.y = std::clamp(p.y, screen.top() + half, std::max(screen.top() + half, screen.bottom() - half));
    return p;
}

Point hubText(const PieGeometry &g)
{
    return hubTextBox(g).center;
}
} // namespace

QVariantList PieController::levels() const
{
    if (!m_levelsCached) {
        m_levelsCache = buildLevels();
        m_levelsCached = true;
    }
    return m_levelsCache;
}

QVariantList PieController::buildLevels() const
{
    QVariantList out;
    if (!m_engine.isOpen()) {
        return out;
    }
    const auto &levels = m_engine.levels();
    // The preview pill: the icon plus a 6 px margin, 6 px past the rim, in
    // on-screen px whatever the zoom: it is there to make a small icon
    // readable (corrected 2026-12-04). PLACEHOLDER margins.
    // All of it at this environment's perceived size (perceivedScale).
    const double scale = perceivedScale();
    const double previewMargin = 6 * scale;
    const double previewIcon = m_previewIconSize * scale;
    const double minIcon = m_minIconSize * scale;
    const auto previewPill = [&] { return previewIcon + 2 * previewMargin; };
    const auto previewGap = [&] { return previewMargin; };
    QStringList path; // ids from the root's first level down to this level
    const QStringList pending = pendingPath();
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const Level &l = levels[i];
        if (i > 0) {
            path << q(l.item->id);
        }
        // A level replaced by a control or reel in its place, or a control
        // that is no longer the newest, is not drawn (rule 2.7).
        const bool hidden = (i + 1 < levels.size() && levels[i + 1].inPlace) || (l.inPlace && i + 1 < levels.size());
        // The rotating pull: the ring is drawn turned by `rotation` (the
        // engine's turn, or the ease back after it); the hub is not (the
        // maintainer, 2026-12-10: it stays upright), so its keys come from
        // the level's own angles.
        // In transform mode the look turns the ring itself by `ringTurn`.
        const double rotation = m_ringTurnTransform ? 0.0 : shownRotation(i);
        PieGeometry hub = l.geometry;
        rotateGeometry(hub, -l.rotation);
        PieGeometry g = hub;
        rotateGeometry(g, rotation);
        // Round a fan, a child ring's hub shows as much as the fan's: its text
        // goes where the fan's does, not half off the screen.
        PieGeometry named = hub;
        if (m_engine.ringsKeepOnScreen() && hub.form == PieForm::Arc) {
            std::size_t base = i;
            while (base > 0 && levels[base].geometry.form == PieForm::Arc) {
                --base;
            }
            const PieGeometry &fan = levels[base].geometry;
            if (fan.form == PieForm::EdgeFan || fan.form == PieForm::CornerFan) {
                named.form = fan.form;
                named.spanStart = fan.spanStart;
                named.span = fan.span;
            }
        }
        const bool newest = i + 1 == levels.size();
        // The slice of the parent pie that opened this level: its direction
        // and the middle of its band, where a control's Back starts its orbit
        // (motion studies: "Back orbits out ... from the chosen slice").
        // Angle -1 when there is no such slice (the root, or a list's row).
        double openedFromAngle = -1;
        Point openedFrom = g.center;
        if (i > 0 && levels[i - 1].geometry.form != PieForm::List) {
            const PieGeometry &pg = levels[i - 1].geometry;
            if (const SliceGeometry *from = sliceFor(pg, l.chosenFromParent)) {
                openedFromAngle = std::fmod(from->center + 360, 360);
                openedFrom = pointAt(pg.center, from->center, (std::max(pg.innerRadius, pg.hubRadius) + pg.radius) / 2);
            }
        }
        // A parent node's name (audit LW-08): on the side clearest of the
        // links to the levels before and after it, just past the node.
        // A parent in a chain is drawn at its node's place, which makes room
        // for a submenu opened inside it; `x` and `y` are that place.
        const Point node = newest ? g.center : m_engine.nodePosition(i);
        double nodeLabelAngleDeg = 180;
        Point nodeLabel = pointAt(node, 180, m_engine.metrics().nodeRadius * m_engine.zoom() * 1.25);
        if (!newest && g.form != PieForm::List) {
            std::vector<double> links;
            if (i > 0) {
                links.push_back(angleOf(node, m_engine.nodePosition(i - 1)));
            }
            links.push_back(angleOf(node, i + 2 == levels.size() ? levels[i + 1].geometry.center : m_engine.nodePosition(i + 1)));
            nodeLabelAngleDeg = nodeLabelAngle(links);
            nodeLabel = pointAt(node, nodeLabelAngleDeg, m_engine.metrics().nodeRadius * m_engine.zoom() * 1.25);
        }
        QVariantList slices;
        for (const SliceGeometry &s : g.slices) {
            const MenuItem &item = l.item->items[s.index];
            const IconBox box = iconBoxOf(g, s);
            const Point preview = previewAt(g, s, previewPill(), previewGap(), m_screen);
            slices << QVariantMap{{QStringLiteral("index"), int(s.index)},
                                  {QStringLiteral("from"), s.from},
                                  {QStringLiteral("to"), s.to},
                                  {QStringLiteral("center"), s.center},
                                  {QStringLiteral("enabled"), s.enabled},
                                  {QStringLiteral("label"), q(item.label)},
                                  {QStringLiteral("icon"), q(item.icon)},
                                  {QStringLiteral("iconX"), box.center.x - m_screen.x()},
                                  {QStringLiteral("iconY"), box.center.y - m_screen.y()},
                                  {QStringLiteral("iconRadius"), box.distance},
                                  {QStringLiteral("iconSize"), box.side},
                                  {QStringLiteral("iconSmall"), box.side > 0 && box.side < minIcon},
                                  {QStringLiteral("previewSize"), previewIcon},
                                  {QStringLiteral("previewX"), preview.x - m_screen.x()},
                                  {QStringLiteral("previewY"), preview.y - m_screen.y()},
                                  {QStringLiteral("shortcut"), q(item.shortcut)},
                                  {QStringLiteral("submenu"), item.isSubmenu()},
                                  {QStringLiteral("id"), q(item.id)},
                                  {QStringLiteral("description"), q(item.description)},
                                  {QStringLiteral("accessibleDescription"), q(item.spokenDescription())},
                                  {QStringLiteral("control"), q(controlTypeName(item.control.type))},
                                  {QStringLiteral("binding"), q(item.control.binding)},
                                  {QStringLiteral("flip"), item.isFlip()},
                                  {QStringLiteral("checked"), item.checked},
                                  {QStringLiteral("busy"), item.busy},
                                  {QStringLiteral("gap"), item.gap},
                                  {QStringLiteral("badge"), q(item.badge)},
                                  {QStringLiteral("app"), item.kind == "app"},
                                  {QStringLiteral("appId"), q(item.appId)},
                                  {QStringLiteral("separator"), item.startsSeparator()},
                                  {QStringLiteral("section"), q(item.section)},
                                  {QStringLiteral("radio"), item.radio},
                                  {QStringLiteral("rowY"), g.form == PieForm::List ? rowTop(g, s.index) : 0.0},
                                  {QStringLiteral("aimed"), newest && m_engine.aimed() == s.index},
                                  {QStringLiteral("pending"), pending == path + QStringList{q(item.id)}},
                                  {QStringLiteral("chosen"), (!newest && levels[i + 1].chosenFromParent == s.index) || pending == path + QStringList{q(item.id)}}};
        }
        if (g.hasBack && i > 0) {
            // The Back slice (decided 2026-12-01): last in the list, `back`
            // true, index -1, named after the level it goes back to.
            const MenuItem &to = *levels[i - 1].item;
            const IconBox backBox = iconBoxOf(g, g.back);
            const Point backPreview = previewAt(g, g.back, previewPill(), previewGap(), m_screen);
            slices << QVariantMap{{QStringLiteral("index"), -1},
                                  {QStringLiteral("back"), true},
                                  {QStringLiteral("from"), g.back.from},
                                  {QStringLiteral("to"), g.back.to},
                                  {QStringLiteral("center"), g.back.center},
                                  {QStringLiteral("enabled"), true},
                                  {QStringLiteral("label"), q(to.label)},
                                  {QStringLiteral("icon"), q(to.icon)},
                                  {QStringLiteral("iconX"), backBox.center.x - m_screen.x()},
                                  {QStringLiteral("iconY"), backBox.center.y - m_screen.y()},
                                  {QStringLiteral("iconRadius"), backBox.distance},
                                  {QStringLiteral("iconSize"), backBox.side},
                                  {QStringLiteral("iconSmall"), backBox.side > 0 && backBox.side < minIcon},
                                  {QStringLiteral("previewSize"), previewIcon},
                                  {QStringLiteral("previewX"), backPreview.x - m_screen.x()},
                                  {QStringLiteral("previewY"), backPreview.y - m_screen.y()},
                                  {QStringLiteral("shortcut"), QString()},
                                  {QStringLiteral("submenu"), false},
                                  {QStringLiteral("id"), QString()},
                                  {QStringLiteral("description"), QString()},
                                  {QStringLiteral("accessibleDescription"), QString()},
                                  {QStringLiteral("control"), QString()},
                                  {QStringLiteral("binding"), QString()},
                                  {QStringLiteral("flip"), false},
                                  {QStringLiteral("checked"), false},
                                  {QStringLiteral("busy"), false},
                                  {QStringLiteral("gap"), false},
                                  {QStringLiteral("badge"), QString()},
                                  {QStringLiteral("app"), false},
                                  {QStringLiteral("appId"), QString()},
                                  {QStringLiteral("separator"), false},
                                  {QStringLiteral("section"), QString()},
                                  {QStringLiteral("radio"), false},
                                  {QStringLiteral("rowY"), 0.0},
                                  {QStringLiteral("aimed"), newest && m_engine.backAimed()},
                                  {QStringLiteral("chosen"), false}};
        }
        out << QVariantMap{{QStringLiteral("x"), node.x - m_screen.x()},
                           {QStringLiteral("y"), node.y - m_screen.y()},
                           {QStringLiteral("form"), int(g.form)},
                           {QStringLiteral("spanStart"), g.spanStart},
                           {QStringLiteral("span"), g.span},
                           {QStringLiteral("hubRadius"), g.hubRadius},
                           {QStringLiteral("rotation"), rotation},
                           {QStringLiteral("hubTextX"), hubText(named).x - m_screen.x()},
                           {QStringLiteral("hubTextY"), hubText(named).y - m_screen.y()},
                           {QStringLiteral("hubTextWidth"), hubTextBox(named).width},
                           {QStringLiteral("hubTextHeight"), hubTextBox(named).height},
                           {QStringLiteral("hubless"), g.hubless},
                           {QStringLiteral("hollow"), g.hollow},
                           {QStringLiteral("homeDotRadius"), g.homeDotRadius},
                           {QStringLiteral("innerRadius"), g.innerRadius},
                           {QStringLiteral("anchorRadius"), g.anchorRadius},
                           {QStringLiteral("radius"), g.radius},
                           {QStringLiteral("rowHeight"), g.rowHeight},
                           {QStringLiteral("width"), g.width},
                           {QStringLiteral("headerHeight"), g.headerHeight},
                           {QStringLiteral("height"), g.form == PieForm::List ? listHeight(g) : 0.0},
                           {QStringLiteral("newest"), newest},
                           {QStringLiteral("nodeRadius"), m_engine.metrics().nodeRadius * m_engine.zoom()},
                           // Anchored on a host widget (the Timepiece's clock): its
                           // node would sit on the widget, which stands for it (LW-70).
                           {QStringLiteral("nodeOnHost"), i == 0 && (g.anchorRadius > 0 || (g.hubless && !g.hollow))},
                           {QStringLiteral("nodeLabelAngle"), nodeLabelAngleDeg},
                           {QStringLiteral("nodeLabelX"), nodeLabel.x - m_screen.x()},
                           {QStringLiteral("nodeLabelY"), nodeLabel.y - m_screen.y()},
                           {QStringLiteral("label"), q(l.item->label)},
                           {QStringLiteral("description"), q(l.item->description)},
                           {QStringLiteral("accessibleDescription"), q(l.item->spokenDescription())},
                           {QStringLiteral("icon"), q(l.item->icon)},
                           {QStringLiteral("appId"), q(l.item->appId)},
                           {QStringLiteral("inPlace"), l.inPlace},
                           {QStringLiteral("openedFromAngle"), openedFromAngle},
                           {QStringLiteral("openedFromX"), openedFrom.x - m_screen.x()},
                           {QStringLiteral("openedFromY"), openedFrom.y - m_screen.y()},
                           {QStringLiteral("hidden"), hidden},
                           {QStringLiteral("path"), path},
                           {QStringLiteral("control"), controlMap(*l.item)},
                           {QStringLiteral("aimedIndex"), newest && m_engine.aimed() ? int(*m_engine.aimed()) : -1},
                           {QStringLiteral("slices"), slices}};
    }
    return out;
}

#include "moc_piecontroller.cpp"
