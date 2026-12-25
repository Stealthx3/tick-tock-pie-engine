// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The remembered zoom, an accessibility setting (maintainer, 2026-12-01;
// docs/decisions.md, docs/zoom.md): each pie and The Timepiece remember their
// own zoom per device, under a key, in ticktockrc [Pie][Zoom]. It is written
// at once, never reset silently, settable and resettable per key, and live in
// every process. Driven through the built QML module, as hosts use it.

#include <QDBusConnection>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QSaveFile>
#include <QTest>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <KConfig>
#include <KConfigGroup>

using namespace Qt::StringLiterals;

namespace
{
const QString configName = u"ticktockrc"_s;
QString configFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u'/' + configName;
}
/// Plasma's kdeglobals, in the same private test-mode config folder.
QString globalsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdeglobals"_s;
}
/// What the file holds for `key`, read fresh as another process would.
QString stored(const QString &key)
{
    KConfig config(configName, KConfig::SimpleConfig);
    return config.group(u"Pie"_s).group(u"Zoom"_s).readEntry(key, u"<none>"_s);
}
void writeOther(const QString &key, const QString &value)
{
    KConfig other(configName, KConfig::SimpleConfig);
    other.group(u"Pie"_s).group(u"Zoom"_s).writeEntry(key, value, KConfig::Notify);
    other.sync();
}
bool near(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}
} // namespace

class RememberedZoomTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Never the maintainer's own ticktockrc.
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(configFile());
        QFile::remove(globalsFile());

        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        m_menu = QString::fromUtf8(f.readAll());

        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&m_engine);
        // Two pies of one host, as the home pie and a Timepiece fan.
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController a: PieController { screen: Qt.rect(0, 0, 1280, 800) }
                property PieController b: PieController { screen: Qt.rect(0, 0, 1280, 800) }
                property QtObject store: RememberedZoom
                property QtObject speed: AnimationSpeed
                // A binding a settings page or The Timepiece's clock would use.
                property real clock: RememberedZoom.revision, RememberedZoom.zoomFor("timepiece/clock")
                function pie(json, key) {
                    return a.summonJson(json, 640, 400, PieController.NodeChain, false, false, key)
                }
                function pieNoKey(json) {
                    return a.summonJson(json, 640, 400, PieController.NodeChain, false)
                }
                function fan(json, key) {
                    return b.summonFanJson(json, 640, 800, PieController.EdgeFan, 270, true, 40,
                                           PieController.NodeChain, false, false, key)
                }
                function ring(json, key) {
                    return a.summonRingJson(json, 600, 360, 80, 80, false, PieController.ChildRing, false, false, key)
                }
            }
        )", QUrl(u"file:///rememberedzoom_test.qml"_s));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
        m_a = m_root->property("a").value<QObject *>();
        m_b = m_root->property("b").value<QObject *>();
        m_store = m_root->property("store").value<QObject *>();
        QVERIFY(m_a && m_b && m_store);
    }

    void init()
    {
        QMetaObject::invokeMethod(m_a, "dismiss");
        QMetaObject::invokeMethod(m_b, "dismiss");
        m_a->setProperty("rememberZoom", true);
        m_a->setProperty("zoomKey", QString());
        for (QObject *pie : {m_a, m_b}) {
            pie->setProperty("controlsAvailable", false);
            pie->setProperty("separateControlZoom", false);
        }
        QMetaObject::invokeMethod(m_store, "resetAll");
    }

    // Decision 18 (2026-12-01): the keys are declared in ticktock-pie.kcfg
    // (KConfigXT, PieSettings) on the same file and group, with the same
    // limits; docs/zoom.md lists exactly those keys.
    void keysAreDeclaredInTheKcfg()
    {
        const QStringList declared = m_store->property("declaredKeys").toStringList();
        QCOMPARE(declared.size(), 23);
        QVERIFY(declared.contains(u"home"_s));
        QVERIFY(declared.contains(u"timepiece/clock"_s));

        QFile kcfg(QStringLiteral(KCFG_FILE));
        QVERIFY(kcfg.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&kcfg);
        QStringList keys;
        QString group, parent, element;
        bool inZoom = false;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                element = xml.name().toString();
                if (element == u"kcfgfile"_s) {
                    QCOMPARE(xml.attributes().value(u"name"_s).toString(), configName);
                } else if (element == u"group"_s) {
                    inZoom = xml.attributes().value(u"name"_s) == u"Zoom"_s;
                    if (inZoom) {
                        group = xml.attributes().value(u"name"_s).toString();
                        parent = xml.attributes().value(u"parentGroupName"_s).toString();
                    }
                } else if (element == u"entry"_s && inZoom) {
                    keys << xml.attributes().value(u"key"_s).toString();
                    QCOMPARE(xml.attributes().value(u"type"_s).toString(), u"Double"_s);
                }
            } else if (inZoom && xml.isCharacters() && !xml.isWhitespace()) {
                const double v = xml.text().toDouble();
                if (element == u"default"_s) {
                    QCOMPARE(v, m_store->property("defaultZoom").toReal());
                } else if (element == u"min"_s) {
                    QCOMPARE(v, m_store->property("minimum").toReal());
                } else if (element == u"max"_s) {
                    QCOMPARE(v, m_store->property("maximum").toReal());
                }
            }
        }
        QVERIFY(!xml.hasError());
        QCOMPARE(group, u"Zoom"_s);
        QCOMPARE(parent, u"Pie"_s);
        QCOMPARE(keys, declared);

        // docs/zoom.md's key table names the same keys.
        QFile doc(QStringLiteral(ZOOM_DOC));
        QVERIFY(doc.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(doc.readAll());
        const qsizetype from = text.indexOf(u"| Key | Element | Host |"_s);
        QVERIFY(from >= 0);
        QStringList documented;
        for (const QString &line : text.mid(from).split(u'\n').mid(2)) {
            if (!line.startsWith(u'|')) {
                break;
            }
            const QString cell = line.section(u'|', 1, 1);
            static const QRegularExpression code(u"`([^`]+)`"_s);
            for (auto it = code.globalMatch(cell); it.hasNext();) {
                documented << it.next().captured(1);
            }
        }
        documented.sort();
        QStringList sorted = declared;
        sorted.sort();
        QCOMPARE(documented, sorted);
    }

    // The animation speed setting for the pie's effects (docs/animation-speed.md):
    // [Animation] AllEffects for all, [Pie] <Effect>Speed for one; read only,
    // live across processes.
    void animationSpeedFollowsTheSetting()
    {
        QObject *speed = m_root->property("speed").value<QObject *>();
        QVERIFY(speed);
        const auto set = [](const QString &group, const QString &key, const QString &value) {
            KConfig other(configName, KConfig::SimpleConfig);
            KConfigGroup g = other.group(group);
            if (value.isEmpty()) {
                g.deleteEntry(key, KConfig::Notify);
            } else {
                g.writeEntry(key, value, KConfig::Notify);
            }
            other.sync();
        };
        const auto settle = [speed] {
            QCoreApplication::processEvents();
            QMetaObject::invokeMethod(speed, "reload"); // as a summon does, with or without D-Bus
        };
        settle();
        QCOMPARE(speed->property("allEffects").toReal(), 1.0); // nothing set: Standard
        QCOMPARE(speed->property("opening").toReal(), 1.0);

        set(u"Animation"_s, u"AllEffects"_s, u"slow"_s);
        settle();
        QCOMPARE(speed->property("allEffects").toReal(), 2.0); // an old stored slow: half speed
        QCOMPARE(speed->property("zoom").toReal(), 2.0);

        set(u"Pie"_s, u"ZoomSpeed"_s, u"off"_s); // one effect overrides AllEffects
        settle();
        QCOMPARE(speed->property("zoom").toReal(), 0.0);
        QCOMPARE(speed->property("opening").toReal(), 2.0);

        set(u"Pie"_s, u"OpeningSpeed"_s, u"Faster"_s); // any case
        set(u"Pie"_s, u"AimHighlightSpeed"_s, u"warp"_s); // not a step: follows AllEffects
        settle();
        QCOMPARE(speed->property("opening").toReal(), 0.5);
        QCOMPARE(speed->property("aimHighlight").toReal(), 2.0);

        // Flip switches follow the controls' own key, else AllEffects.
        QCOMPARE(speed->property("controls").toReal(), 2.0);
        set(u"Controls"_s, u"ControlsSpeed"_s, u"faster"_s);
        settle();
        QCOMPARE(speed->property("controls").toReal(), 0.5);
        QCOMPARE(speed->property("opening").toReal(), 0.5);
        set(u"Controls"_s, u"ControlsSpeed"_s, QString());
        settle();
        QCOMPARE(speed->property("controls").toReal(), 2.0);

        // The steps: the settings page's Disabled, 2x, 1.5x, 1x and 0.5x, and
        // slow, which it no longer offers.
        const QList<std::pair<QString, qreal>> steps = {{u"off"_s, 0}, {u"faster"_s, 0.5}, {u"fast"_s, 2.0 / 3}, {u"standard"_s, 1}, {u"slower"_s, 2}, {u"slow"_s, 2}};
        for (const auto &[step, factor] : steps) {
            set(u"Animation"_s, u"AllEffects"_s, step);
            settle();
            QCOMPARE(speed->property("closing").toReal(), factor);
        }

        // Read only: the engine never writes them.
        for (const QString &key : {u"OpeningSpeed"_s, u"ZoomSpeed"_s, u"AimHighlightSpeed"_s}) {
            set(u"Pie"_s, key, QString());
        }
        set(u"Animation"_s, u"AllEffects"_s, QString());
        settle();
        QCOMPARE(speed->property("zoom").toReal(), 1.0);
        KConfig file(configName, KConfig::SimpleConfig);
        QVERIFY(!file.group(u"Animation"_s).hasKey("AllEffects"));
    }

    // Plasma's global animation speed (kdeglobals [KDE] AnimationDurationFactor)
    // is the all-effects factor; the old [Animation] AllEffects counts only
    // while Plasma's key is unset and [Animation] MovedToPlasma is not true.
    // Read only: the engine writes neither file.
    void plasmaAnimationSpeed()
    {
        QObject *speed = m_root->property("speed").value<QObject *>();
        QVERIFY(speed);
        const auto set = [](const QString &file, const QString &group, const QString &key, const QString &value, bool notify = true) {
            KConfig other(file, KConfig::SimpleConfig);
            KConfigGroup g = other.group(group);
            if (value.isEmpty()) {
                g.deleteEntry(key, notify ? KConfig::Persistent | KConfig::Notify : KConfig::Persistent);
            } else {
                g.writeEntry(key, value, notify ? KConfig::Persistent | KConfig::Notify : KConfig::Persistent);
            }
            QVERIFY(other.sync());
        };
        const auto plasma = [&](const QString &value, bool notify = true) {
            set(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, value, notify);
        };
        const auto old = [&](const QString &value) {
            set(configName, u"Animation"_s, u"AllEffects"_s, value);
        };
        const auto moved = [&](const QString &value) {
            set(configName, u"Animation"_s, u"MovedToPlasma"_s, value);
        };
        const auto pie = [&](const QString &key, const QString &value) {
            set(configName, u"Pie"_s, key, value);
        };
        const auto settle = [speed] {
            QCoreApplication::processEvents();
            QMetaObject::invokeMethod(speed, "reload"); // as a summon does, with or without D-Bus
        };
        const auto all = [&]() {
            settle();
            return speed->property("allEffects").toReal();
        };
        // A clean slate: none of the keys.
        plasma(QString());
        old(QString());
        moved(QString());
        pie(u"OpeningSpeed"_s, QString());
        QCOMPARE(all(), 1.0);

        // Plasma's key alone: it is the factor, for every effect.
        plasma(u"2"_s);
        QCOMPARE(all(), 2.0);
        QCOMPARE(speed->property("opening").toReal(), 2.0);
        QCOMPARE(speed->property("controls").toReal(), 2.0);
        plasma(u"0.5"_s);
        QCOMPARE(all(), 0.5);
        plasma(u"0"_s); // instant
        QCOMPARE(all(), 0.0);
        QCOMPARE(speed->property("zoom").toReal(), 0.0);
        plasma(u"-3"_s); // negative reads as 0
        QCOMPARE(all(), 0.0);
        plasma(u"banana"_s); // not a number: as unset
        QCOMPARE(all(), 1.0);

        // Plasma's key wins over the old one, moved or not.
        old(u"faster"_s);
        plasma(u"2"_s);
        QCOMPARE(all(), 2.0);
        moved(u"true"_s);
        QCOMPARE(all(), 2.0);
        moved(QString());

        // The old AllEffects counts while Plasma's key is absent and nothing is moved.
        plasma(QString());
        QCOMPARE(all(), 0.5);
        old(u"slower"_s);
        QCOMPARE(all(), 2.0);

        // Moved: the old key is ignored, so unset Plasma's key means Standard
        // (the slider back at 1x deletes Plasma's key).
        moved(u"true"_s);
        QCOMPARE(all(), 1.0);
        QCOMPARE(speed->property("opening").toReal(), 1.0);
        moved(u"false"_s); // only "true" marks it
        QCOMPARE(all(), 2.0);
        moved(u"true"_s);
        plasma(u"0.5"_s);
        QCOMPARE(all(), 0.5);

        // A per-effect key still wins over either source.
        pie(u"OpeningSpeed"_s, u"off"_s);
        QCOMPARE(all(), 0.5);
        QCOMPARE(speed->property("opening").toReal(), 0.0);
        QCOMPARE(speed->property("closing").toReal(), 0.5);
        pie(u"OpeningSpeed"_s, u"warp"_s); // not a step: follows the all-effects factor
        settle();
        QCOMPARE(speed->property("opening").toReal(), 0.5);
        pie(u"OpeningSpeed"_s, QString());

        // Read only: neither file gains a key from the engine.
        plasma(QString());
        old(QString());
        moved(QString());
        QCOMPARE(all(), 1.0);
        KConfig globals(u"kdeglobals"_s, KConfig::SimpleConfig);
        QVERIFY(!globals.group(u"KDE"_s).hasKey("AnimationDurationFactor"));
        KConfig file(configName, KConfig::SimpleConfig);
        QVERIFY(!file.group(u"Animation"_s).hasKey("MovedToPlasma"));
    }

    // A change of kdeglobals, with a notice or without one, and the marker
    // arriving through ticktockrc, apply live with no summon.
    void plasmaAnimationSpeedIsLive()
    {
        QObject *speed = m_root->property("speed").value<QObject *>();
        QVERIFY(speed);
        const auto write = [](const QString &file, const QString &group, const QString &key, const QString &value, bool notify) {
            KConfig other(file, KConfig::SimpleConfig);
            KConfigGroup g = other.group(group);
            const KConfig::WriteConfigFlags flags = notify ? KConfig::Persistent | KConfig::Notify : KConfig::Persistent;
            if (value.isEmpty()) {
                g.deleteEntry(key, flags);
            } else {
                g.writeEntry(key, value, flags);
            }
            QVERIFY(other.sync());
        };
        const auto allEffects = [speed] {
            return speed->property("allEffects").toReal();
        };
        write(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, QString(), false);
        write(configName, u"Animation"_s, u"AllEffects"_s, QString(), false);
        write(configName, u"Animation"_s, u"MovedToPlasma"_s, QString(), false);
        QTRY_COMPARE(allEffects(), 1.0);

        write(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, u"2"_s, false); // no notice: the file watch
        QTRY_COMPARE_WITH_TIMEOUT(allEffects(), 2.0, 3000);
        write(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, u"0.25"_s, true);
        QTRY_COMPARE_WITH_TIMEOUT(allEffects(), 0.25, 3000);
        QCOMPARE(speed->property("swap").toReal(), 0.25);

        // The KCM deletes its key at 1x: the old key shows through until the
        // marker is set, which comes through ticktockrc.
        write(configName, u"Animation"_s, u"AllEffects"_s, u"faster"_s, true);
        write(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, QString(), true);
        QTRY_COMPARE_WITH_TIMEOUT(allEffects(), 0.5, 3000);
        write(configName, u"Animation"_s, u"MovedToPlasma"_s, u"true"_s, true);
        QTRY_COMPARE_WITH_TIMEOUT(allEffects(), 1.0, 3000);

        write(configName, u"Animation"_s, u"AllEffects"_s, QString(), false);
        write(configName, u"Animation"_s, u"MovedToPlasma"_s, QString(), false);
        QTRY_COMPARE_WITH_TIMEOUT(allEffects(), 1.0, 3000);
    }

    // Two quick writes from another process to different groups, each with
    // KConfig::Notify, with no summon to reread: both arrive through
    // KConfigWatcher (a flake seen in tick-tock-controls; context pies saw the
    // second write missed about one run in three).
    void quickWritesToTwoGroupsBothArrive()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("no session bus: run under dbus-run-session");
        }
        QObject *speed = m_root->property("speed").value<QObject *>();
        const auto write = [](const QString &group, const QString &key, const QString &value) {
            KConfig other(configName, KConfig::SimpleConfig);
            if (value.isEmpty()) {
                other.group(group).deleteEntry(key, KConfig::Notify);
            } else {
                other.group(group).writeEntry(key, value, KConfig::Notify);
            }
            other.sync();
        };
        for (int round = 0; round < 20; ++round) {
            const bool odd = round % 2;
            write(u"Animation"_s, u"AllEffects"_s, odd ? u"slow"_s : u"fast"_s);
            write(u"Pie"_s, u"ZoomSpeed"_s, odd ? u"off"_s : u"slower"_s);
            QTRY_COMPARE_WITH_TIMEOUT(speed->property("allEffects").toReal(), odd ? 2.0 : 2.0 / 3, 3000);
            QTRY_COMPARE_WITH_TIMEOUT(speed->property("zoom").toReal(), odd ? 0.0 : 2.0, 3000);
        }
        write(u"Animation"_s, u"AllEffects"_s, QString());
        write(u"Pie"_s, u"ZoomSpeed"_s, QString());
        QTRY_COMPARE(speed->property("zoom").toReal(), 1.0);
    }

    void nothingStored()
    {
        QCOMPARE(zoomFor(u"home"_s), 1.0);
        QCOMPARE(m_store->property("defaultZoom").toReal(), 1.0);
        QCOMPARE(m_store->property("minimum").toReal(), 0.5);
        QCOMPARE(m_store->property("maximum").toReal(), 3.0);
        QCOMPARE(m_store->property("step").toReal(), 1.12);
        QVERIFY(m_store->property("keys").toStringList().isEmpty());
        QVERIFY(m_a->property("rememberZoom").toBool());
    }

    // Each pie keeps its own zoom, written to the file as the gesture rests.
    void eachPieRemembersItsOwn()
    {
        QVERIFY(call("pie", u"home"_s));
        QCOMPARE(m_a->property("activeZoomKey").toString(), u"home"_s);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 2));
        const double grown = 1.12 * 1.12;
        QVERIFY(near(zoom(m_a), grown));
        QVERIFY(near(zoomFor(u"home"_s), grown));
        QTRY_VERIFY(near(stored(u"home"_s).toDouble(), grown));
        QMetaObject::invokeMethod(m_a, "dismiss");

        // A Timepiece fan has its own key: still at the default.
        QVERIFY(call("fan", u"timepiece/home"_s));
        QCOMPARE(zoom(m_b), 1.0);
        QMetaObject::invokeMethod(m_b, "zoomBy", Q_ARG(int, -1));
        QVERIFY(near(zoomFor(u"timepiece/home"_s), 1 / 1.12));
        QVERIFY(near(zoomFor(u"home"_s), grown));
        const QVariantMap level = m_b->property("levels").toList().first().toMap();
        QVERIFY(near(level.value(u"radius"_s).toReal(), 150 / 1.12));

        // Home again, at its own size.
        QVERIFY(call("pie", u"home"_s));
        QVERIFY(near(zoom(m_a), grown));
        QCOMPARE(m_store->property("keys").toStringList(), (QStringList{u"home"_s, u"timepiece/home"_s}));
    }

    // Zooming writes once, after the last notch, and is here at once (the
    // maintainer, 2026-12-16: zoom lagged). Nothing waiting is lost to the
    // settings page, another process, a reset or the program quitting.
    void aGestureIsWrittenOnce()
    {
        QVERIFY(call("pie", u"home"_s));
        double z = 1;
        for (int i = 0; i < 8; ++i) {
            QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
            z *= 1.12;
            QVERIFY(near(zoomFor(u"home"_s), z));
            QTest::qWait(30); // as a wheel turns
            QCOMPARE(stored(u"home"_s), u"<none>"_s);
        }
        // The settings page sets another element, another process writes a
        // third, meanwhile: theirs arrive, and this one is not undone.
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"status"_s), Q_ARG(qreal, 1.5));
        writeOther(u"table"_s, u"2"_s);
        QMetaObject::invokeMethod(m_store, "reload");
        QCOMPARE(zoomFor(u"table"_s), 2.0);
        QCOMPARE(stored(u"status"_s).toDouble(), 1.5);
        QVERIFY(near(zoom(m_a), z));
        QTRY_VERIFY(near(stored(u"home"_s).toDouble(), z));
        QCOMPARE(stored(u"status"_s).toDouble(), 1.5);
        QCOMPARE(stored(u"table"_s).toDouble(), 2.0);

        // Reset right after a notch: the notch does not come back.
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
        QMetaObject::invokeMethod(m_store, "reset", Q_ARG(QString, u"home"_s));
        QCOMPARE(zoom(m_a), 1.0);
        QTest::qWait(400);
        QCOMPARE(stored(u"home"_s), u"<none>"_s);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
        QMetaObject::invokeMethod(m_store, "resetAll");
        QTest::qWait(400);
        QCOMPARE(stored(u"home"_s), u"<none>"_s);
        QCOMPARE(zoom(m_a), 1.0);

        // The program quits before the write was due.
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 2));
        QCOMPARE(stored(u"home"_s), u"<none>"_s);
        QVERIFY(QMetaObject::invokeMethod(QCoreApplication::instance(), "aboutToQuit"));
        QVERIFY(near(stored(u"home"_s).toDouble(), 1.12 * 1.12));
    }

    // A control has its own zoom (the maintainer, 2026-12-16), remembered by
    // what it is: the same reel from the home pie and from a fan, a dial by
    // its binding, the pies' own zooms untouched.
    void controlsRememberTheirOwn()
    {
        const QString reel = u"control/a-z-reel"_s, dial = u"control/output-volume"_s;
        for (QObject *pie : {m_a, m_b}) {
            pie->setProperty("controlsAvailable", true);
            pie->setProperty("separateControlZoom", true);
        }
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, 1.25));
        QVERIFY(call("pie", u"home"_s, controlMenu(240)));
        QCOMPARE(m_a->property("controlZoomKey").toString(), QString());
        openSlice(m_a, 0); // Apps, 240 of them: a reel
        QCOMPARE(m_a->property("controlZoomKey").toString(), reel);
        QCOMPARE(m_a->property("controlZoom").toReal(), 1.25); // the pie's, not stored
        QVERIFY(!isSet(reel));
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 2));
        const double own = 1.25 * 1.12 * 1.12;
        QVERIFY(near(m_a->property("controlZoom").toReal(), own));
        QCOMPARE(zoom(m_a), 1.25);
        QTRY_VERIFY(near(stored(reel).toDouble(), own));
        QCOMPARE(stored(u"home"_s).toDouble(), 1.25);
        QMetaObject::invokeMethod(m_a, "back");
        QCOMPARE(zoom(m_a), 1.25);
        QCOMPARE(m_a->property("controlZoomKey").toString(), QString());

        // The volume dial has not been zoomed: the pie's size.
        openSlice(m_a, 1);
        QCOMPARE(m_a->property("controlZoomKey").toString(), dial);
        QCOMPARE(m_a->property("controlZoom").toReal(), 1.25);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, -1));
        QTRY_VERIFY(near(stored(dial).toDouble(), 1.25 / 1.12));
        QVERIFY(near(stored(reel).toDouble(), own));

        // From another pie, at another zoom: the same reel, the same size.
        QVERIFY(call("fan", u"timepiece/home"_s, controlMenu(12)));
        openSlice(m_b, 0);
        QVERIFY(near(m_b->property("controlZoom").toReal(), own));
        QCOMPARE(zoom(m_b), 1.0);

        // Reset, set on the settings page and by another process: live.
        QMetaObject::invokeMethod(m_store, "reset", Q_ARG(QString, reel));
        QCOMPARE(m_b->property("controlZoom").toReal(), 1.0);
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, reel), Q_ARG(qreal, 2.0));
        QCOMPARE(m_b->property("controlZoom").toReal(), 2.0);
        writeOther(reel, u"0.75"_s);
        QMetaObject::invokeMethod(m_store, "reload");
        QCOMPARE(m_b->property("controlZoom").toReal(), 0.75);
        QCOMPARE(zoom(m_b), 1.0);

        // Not remembering: its own all the same while the pie is open.
        m_b->setProperty("rememberZoom", false);
        QVERIFY(call("fan", u"timepiece/home"_s, controlMenu(12)));
        openSlice(m_b, 0);
        QCOMPARE(m_b->property("controlZoom").toReal(), 1.0);
        QMetaObject::invokeMethod(m_b, "zoomBy", Q_ARG(int, 1));
        QVERIFY(near(m_b->property("controlZoom").toReal(), 1.12));
        QCOMPARE(zoomFor(reel), 0.75);
        m_b->setProperty("rememberZoom", true);
    }

    // A control's zoom says only controlGeometryChanged: no changed(), no new
    // `levels` (over 200 apps, converted at every read), and the levels agree
    // with `zoom` for a reader that knows only those. A host that does not
    // tell the two apart gets what it always did.
    void aControlsZoomLeavesTheLevelsAlone()
    {
        m_a->setProperty("controlsAvailable", true);
        m_a->setProperty("screen", QRectF(100, 50, 1280, 800)); // not at the origin
        for (const bool separate : {true, false}) {
            m_a->setProperty("separateControlZoom", separate);
            QMetaObject::invokeMethod(m_store, "resetAll");
            QVERIFY(call("pie", u"home"_s, controlMenu(240)));
            openSlice(m_a, 0);
            const auto entry = [&] {
                return m_a->property("levels").toList().last().toMap();
            };
            const auto agree = [&](const QVariantMap &lv) {
                const QPointF c = m_a->property("controlCenter").toPointF();
                return near(c.x(), lv.value(u"x"_s).toReal()) && near(c.y(), lv.value(u"y"_s).toReal())
                    && near(m_a->property("controlRadius").toReal(), lv.value(u"radius"_s).toReal())
                    && near(m_a->property("controlHubRadius").toReal(), lv.value(u"hubRadius"_s).toReal());
            };
            const QVariantList levels = m_a->property("levels").toList();
            QCOMPARE(entry().value(u"slices"_s).toList().size(), 240);
            QVERIFY(agree(entry()));
            QSignalSpy changed(m_a, SIGNAL(changed()));
            QSignalSpy moved(m_a, SIGNAL(controlGeometryChanged()));
            for (int i = 0; i < 5; ++i) {
                QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 1));
            }
            const double z = std::pow(1.12, 5);
            QTest::qWait(400); // the write and what comes back from it
            QVERIFY(near(m_a->property("controlZoom").toReal(), z));
            QVERIFY(near(m_a->property("controlRadius").toReal(), 150 * z));
            QCOMPARE(moved.size(), 5);
            if (separate) {
                QCOMPARE(changed.size(), 0);
                QCOMPARE(m_a->property("levels").toList(), levels);
                QCOMPARE(zoom(m_a), 1.0);
                // Built again for another reason: still the pie's size.
                m_a->setProperty("previewIconSize", 30);
                QVERIFY(near(entry().value(u"radius"_s).toReal(), 150));
                m_a->setProperty("previewIconSize", 28);
            } else {
                QCOMPARE(changed.size(), 5);
                QVERIFY(near(zoom(m_a), z));
                QVERIFY(agree(entry()));
                QTRY_VERIFY(near(stored(u"home"_s).toDouble(), z));
                QVERIFY(!isSet(u"control/a-z-reel"_s));
            }
            QMetaObject::invokeMethod(m_a, "dismiss");
            QCOMPARE(m_a->property("controlRadius").toReal(), 0.0);
        }
        m_a->setProperty("screen", QRectF(0, 0, 1280, 800));
    }

    // The key: a summon's own wins, then the controller's zoomKey, then the
    // menu root's id.
    void keyFallbacks()
    {
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"windows"_s), Q_ARG(qreal, 1.5));
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"window"_s), Q_ARG(qreal, 2.0));
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"table"_s), Q_ARG(qreal, 0.75));

        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(m_root.data(), "pieNoKey", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, m_menu)));
        QVERIFY(ok.toBool());
        QCOMPARE(m_a->property("activeZoomKey").toString(), u"windows"_s); // the root's id
        QCOMPARE(zoom(m_a), 1.5);

        m_a->setProperty("zoomKey", u"window"_s);
        QVERIFY(QMetaObject::invokeMethod(m_root.data(), "pieNoKey", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, m_menu)));
        QCOMPARE(m_a->property("activeZoomKey").toString(), u"window"_s);
        QCOMPARE(zoom(m_a), 2.0);

        QVERIFY(call("ring", u"table"_s));
        QCOMPARE(m_a->property("activeZoomKey").toString(), u"table"_s);
        QCOMPARE(zoom(m_a), 0.75);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QCOMPARE(m_a->property("activeZoomKey").toString(), QString());
    }

    // The settings page: set, reset one, reset all, each written at once; an
    // open pie follows live.
    void settingsPageAndLiveChanges()
    {
        QVERIFY(call("pie", u"home"_s));
        QSignalSpy changed(m_store, SIGNAL(zoomChanged(QString)));
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, 2.5));
        QCOMPARE(zoom(m_a), 2.5); // live, the pie is open
        QCOMPARE(stored(u"home"_s).toDouble(), 2.5);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.at(0).at(0).toString(), u"home"_s);

        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"status"_s), Q_ARG(qreal, 1.25));
        QMetaObject::invokeMethod(m_store, "reset", Q_ARG(QString, u"home"_s));
        QCOMPARE(zoom(m_a), 1.0);
        QCOMPARE(stored(u"home"_s), u"<none>"_s);
        QCOMPARE(stored(u"status"_s).toDouble(), 1.25);
        QVERIFY(!isSet(u"home"_s));
        QVERIFY(isSet(u"status"_s));

        QMetaObject::invokeMethod(m_store, "resetAll");
        QCOMPARE(stored(u"status"_s), u"<none>"_s);
        QVERIFY(m_store->property("keys").toStringList().isEmpty());
        QCOMPARE(zoomFor(u"status"_s), 1.0);
    }

    // Values set by hand are never rewritten: out of range is clamped on use
    // only, and a value that is not a number reads as the default but stays.
    void neverResetSilently()
    {
        writeOther(u"status"_s, u"7"_s);
        writeOther(u"notification"_s, u"large"_s);
        QMetaObject::invokeMethod(m_store, "reload");
        QCOMPARE(zoomFor(u"status"_s), 3.0);
        QCOMPARE(zoomFor(u"notification"_s), 1.0);
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, 1.5));
        QCOMPARE(stored(u"status"_s), u"7"_s);
        QCOMPARE(stored(u"notification"_s), u"large"_s);
        // Opening that pie and not zooming leaves it alone too.
        QVERIFY(call("pie", u"status"_s));
        QCOMPARE(zoom(m_a), 3.0);
        QMetaObject::invokeMethod(m_a, "dismiss");
        QCOMPARE(stored(u"status"_s), u"7"_s);
        // Reset is the user's: it removes even the unreadable one.
        QMetaObject::invokeMethod(m_store, "reset", Q_ARG(QString, u"notification"_s));
        QCOMPARE(stored(u"notification"_s), u"<none>"_s);
    }

    void clampedAndGuarded()
    {
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, 10));
        QCOMPARE(zoomFor(u"home"_s), 3.0);
        QMetaObject::invokeMethod(m_store, "zoomBy", Q_ARG(QString, u"home"_s), Q_ARG(int, -100));
        QCOMPARE(zoomFor(u"home"_s), 0.5);
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, qQNaN()));
        QCOMPARE(zoomFor(u"home"_s), 0.5);
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, QString()), Q_ARG(qreal, 2.0));
        QCOMPARE(m_store->property("keys").toStringList(), QStringList{u"home"_s});
    }

    // rememberZoom off: nothing read, nothing written.
    void rememberZoomOff()
    {
        QMetaObject::invokeMethod(m_store, "setZoomFor", Q_ARG(QString, u"home"_s), Q_ARG(qreal, 2.0));
        QSignalSpy spy(m_a, SIGNAL(rememberZoomChanged()));
        m_a->setProperty("rememberZoom", false);
        QCOMPARE(spy.size(), 1);
        QVERIFY(call("pie", u"home"_s));
        QCOMPARE(zoom(m_a), 1.0);
        QMetaObject::invokeMethod(m_a, "zoomBy", Q_ARG(int, 3));
        QCOMPARE(zoomFor(u"home"_s), 2.0);
        // A summon over the open pie (home and context swapping) keeps its size.
        QVERIFY(call("pie", u"home"_s));
        QVERIFY(near(zoom(m_a), 1.12 * 1.12 * 1.12));
    }

    // Another process (here: its own KConfig, as another host or the settings
    // page writes it) changes a zoom; it arrives through KConfigWatcher and an
    // open pie with that key follows live.
    void changeFromAnotherProcess()
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QSKIP("KConfigWatcher needs a D-Bus session bus (ctest runs this under dbus-run-session where it exists)");
        }
        QVERIFY(call("fan", u"timepiece/status"_s));
        writeOther(u"timepiece/status"_s, u"1.75"_s);
        writeOther(u"timepiece/clock"_s, u"1.4"_s);
        QTRY_COMPARE(zoom(m_b), 1.75);
        QTRY_COMPARE(m_root->property("clock").toReal(), 1.4);
    }

    // Audit LW-78: a ticktockrc copied in, synced or edited by hand changes
    // the file with no KConfig notice; the open pie still follows it, also
    // after an atomic replace (a new file renamed over the old one, which
    // drops it from a plain file watch). Needs no session bus.
    void fileChangedOnDiskAppliesLive()
    {
        QVERIFY(call("fan", u"timepiece/status"_s));
        const auto replace = [](const QByteArray &value) {
            QSaveFile f(configFile());
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Pie][Zoom]\ntimepiece/status=" + value + "\n");
            QVERIFY(f.commit());
        };
        replace("1.6");
        QTRY_COMPARE(zoom(m_b), 1.6);
        replace("1.3"); // the watch was re-armed after the first replace
        QTRY_COMPARE(zoom(m_b), 1.3);
        {
            QFile f(configFile()); // written in place, as a plain copy does
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("[Pie][Zoom]\ntimepiece/status=2\n");
        }
        QTRY_COMPARE(zoom(m_b), 2.0);
    }

    // A notice that never arrives (kwriteconfig6 --notify exits before
    // KConfig sends it, or there is no session bus: tick-tock-table#117).
    // The next summon rereads ticktockrc itself, so neither the remembered
    // zoom nor the [Pie] speeds are stale when they are used. Written without
    // Notify and summoned before any event runs, so no watcher carried it.
    void aMissedNoticeIsReadAtTheNextSummon()
    {
        QObject *speed = m_root->property("speed").value<QObject *>();
        QVERIFY(speed);
        QVERIFY(speed->property("opening").toReal() != 2.0);
        QCOMPARE(zoomFor(u"home"_s), 1.0);
        {
            KConfig other(configName, KConfig::SimpleConfig);
            other.group(u"Pie"_s).group(u"Zoom"_s).writeEntry(u"home"_s, u"1.8"_s);
            other.group(u"Pie"_s).writeEntry(u"OpeningSpeed"_s, u"slower"_s);
            QVERIFY(other.sync());
        }
        QVERIFY(call("pie", u"home"_s));
        QCOMPARE(zoom(m_a), 1.8);
        QCOMPARE(speed->property("opening").toReal(), 2.0);

        KConfig other(configName, KConfig::SimpleConfig);
        other.group(u"Pie"_s).deleteEntry(u"OpeningSpeed"_s);
        QVERIFY(other.sync());
    }

    // Effects that run between summons, such as the Table's lift, read the
    // speeds then: a lost `kwriteconfig6 --notify` of AllEffects off (seen on
    // the Dell, tick-tock-table#119) must still turn the motion off, and back
    // on, with no summon and no notice (the file watch).
    void followsAllEffectsWithoutNotify()
    {
        QObject *speed = m_root->property("speed").value<QObject *>();
        QVERIFY(speed);
        const auto write = [](const QString &value) {
            KConfig other(configName, KConfig::SimpleConfig);
            KConfigGroup g = other.group(u"Animation"_s);
            if (value.isEmpty()) {
                g.deleteEntry("AllEffects"); // no Notify
            } else {
                g.writeEntry("AllEffects", value); // no Notify
            }
            QVERIFY(other.sync());
        };
        write(u"standard"_s);
        QTRY_COMPARE(speed->property("allEffects").toReal(), 1.0);
        write(u"off"_s);
        QTRY_COMPARE(speed->property("allEffects").toReal(), 0.0);
        QCOMPARE(speed->property("opening").toReal(), 0.0);
        QCOMPARE(speed->property("zoom").toReal(), 0.0);
        write(u"standard"_s);
        QTRY_COMPARE(speed->property("opening").toReal(), 1.0);
        write(QString());
        QTRY_COMPARE(speed->property("allEffects").toReal(), 1.0);
    }

private:
    static double zoom(QObject *o)
    {
        return o->property("zoom").toReal();
    }
    double zoomFor(const QString &key)
    {
        qreal z = -1;
        QMetaObject::invokeMethod(m_store, "zoomFor", Q_RETURN_ARG(qreal, z), Q_ARG(QString, key));
        return z;
    }
    bool isSet(const QString &key)
    {
        bool set = false;
        QMetaObject::invokeMethod(m_store, "isSet", Q_RETURN_ARG(bool, set), Q_ARG(QString, key));
        return set;
    }
    /// A long level (a reel), a dial and two plain slices.
    static QString controlMenu(int apps)
    {
        QStringList items;
        for (int i = 0; i < apps; ++i) {
            items << uR"({"id": "app%1", "label": "Application %1", "icon": "application-x-executable", "action": {"type": "t"}})"_s.arg(i);
        }
        return uR"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "h", "label": "Home", "items": [
            {"id": "apps", "label": "Apps", "items": [%1]},
            {"id": "vol", "label": "Volume", "control": {"type": "dial", "binding": "output-volume"}},
            {"id": "a", "label": "A", "action": {"type": "t"}}, {"id": "b", "label": "B", "action": {"type": "t"}}]}})"_s.arg(items.join(u','));
    }
    /// Opens slice `index` of the newest level by key.
    static void openSlice(QObject *pie, int index)
    {
        for (int i = 0; i < 8 && pie->property("aimedIndex").toInt() != index; ++i) {
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        }
        QMetaObject::invokeMethod(pie, "select");
        QVERIFY(pie->property("controlActive").toBool());
    }
    bool call(const char *fn, const QString &key, const QString &menu = {})
    {
        QVariant ok;
        if (!QMetaObject::invokeMethod(m_root.data(), fn, Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, menu.isEmpty() ? m_menu : menu), Q_ARG(QVariant, key))) {
            return false;
        }
        return ok.toBool();
    }

    QQmlEngine m_engine;
    QScopedPointer<QObject> m_root;
    QObject *m_a = nullptr;
    QObject *m_b = nullptr;
    QObject *m_store = nullptr;
    QString m_menu;
};

QTEST_MAIN(RememberedZoomTest)
#include "rememberedzoom_test.moc"
