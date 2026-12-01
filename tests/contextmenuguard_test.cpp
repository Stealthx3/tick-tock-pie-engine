// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ContextMenuGuard: a context-menu event at (0, 0) on a Qt Quick window with
// no active focus item crashes Qt 6.11 and 6.12 (a right-press on the screen's
// top-left pixel took plasmashell down, 2026-11-30; tick-tock-table#25).
// Importing org.ticktock.pieengine installs one application-wide guard that
// swallows exactly that event, on every Qt Quick window, and lets every other
// one through.
//
// `--unguarded` sends the crashing event without importing the module, to
// show the bug in this Qt: it dies with SIGSEGV where Qt is affected (Arch's
// Qt 6.12.1, the Dell's 6.11.2). Not run by ctest.

#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <cstdio>

namespace
{
// Counts the context-menu events that reach the window. The guard is an
// application-wide event filter, so it runs before the window's own event():
// what is counted here is what the guard let through. Counting at an item
// would depend on Qt Quick delivering the event to items, which it does only
// since Qt 6.9 (6.8 drops it in the window).
class CountingWindow : public QQuickWindow
{
public:
    int seen = 0;

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ContextMenu) {
            ++seen;
        }
        return QQuickWindow::event(event);
    }
};

// An item that takes the context-menu events Qt Quick delivers to it (Qt 6.9
// and later), as a scene would. The crash happens on the way to it.
class Catcher : public QQuickItem
{
public:
    int seen = 0;

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ContextMenu) {
            ++seen;
            event->accept();
            return true;
        }
        return QQuickItem::event(event);
    }
};

// A plain QWindow: not Qt Quick, so the guard leaves it alone.
class PlainWindow : public QWindow
{
public:
    int seen = 0;

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ContextMenu) {
            ++seen;
            return true;
        }
        return QWindow::event(event);
    }
};

void send(QObject *to, QContextMenuEvent::Reason reason, QPoint pos)
{
    QContextMenuEvent event(reason, pos, pos);
    QCoreApplication::sendEvent(to, &event);
}
} // namespace

class ContextMenuGuardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Importing the module is all a host does; the guard comes with it.
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&m_engine);
        component.setData("import QtQuick\nimport org.ticktock.pieengine\nQtObject {}", QUrl(QStringLiteral("file:///guard_test.qml")));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
        // The loader thread may load the plugin: the install is then queued to
        // this thread and has run by the time the event loop turns once.
        QCoreApplication::processEvents();
        int guards = 0;
        for (QObject *child : QCoreApplication::instance()->children()) {
            guards += qstrcmp(child->metaObject()->className(), "ContextMenuGuard") == 0;
        }
        QCOMPARE(guards, 1); // installed by the import alone

        m_window.resize(200, 200);
        m_catcher.setParentItem(m_window.contentItem());
        m_catcher.setSize(QSizeF(200, 200));
        QVERIFY(!m_window.activeFocusItem());
    }

    // The event that crashes Qt is swallowed; the window lives.
    void nullPositionWithNoFocusItemIsSwallowed()
    {
        send(&m_window, QContextMenuEvent::Mouse, {0, 0});
        QCOMPARE(m_window.seen, 0);
        send(&m_window, QContextMenuEvent::Keyboard, {});
        QCOMPARE(m_window.seen, 0);
        QCOMPARE(m_catcher.seen, 0);
    }

    // Any other position reaches the window (and, since Qt 6.9, the scene) as before.
    void otherPositionsPassThrough()
    {
        const int before = m_window.seen;
        send(&m_window, QContextMenuEvent::Mouse, {20, 20});
        send(&m_window, QContextMenuEvent::Mouse, {0, 1});
        QCOMPARE(m_window.seen, before + 2);
    }

    // Every Qt Quick window of the process is guarded, including one created
    // after the import (a pie window, an overlay).
    void everyQuickWindowIsGuarded()
    {
        CountingWindow later;
        later.resize(100, 100);
        Catcher c;
        c.setParentItem(later.contentItem());
        c.setSize(QSizeF(100, 100));
        send(&later, QContextMenuEvent::Mouse, {0, 0});
        QCOMPARE(later.seen, 0);
        send(&later, QContextMenuEvent::Mouse, {10, 10});
        QCOMPARE(later.seen, 1);
    }

    // With an active focus item Qt maps it safely: the event goes through.
    void withAFocusItemItPassesThrough()
    {
        CountingWindow focused;
        focused.resize(100, 100);
        Catcher c;
        c.setParentItem(focused.contentItem());
        c.setSize(QSizeF(100, 100));
        c.setFocus(true);
        focused.show();
        focused.requestActivate();
        if (!QTest::qWaitForWindowActive(&focused) || !focused.activeFocusItem()) {
            QSKIP("this platform does not activate windows; the focus case is not testable here");
        }
        send(&focused, QContextMenuEvent::Keyboard, {});
        QCOMPARE(focused.seen, 1);
    }

    // Windows that are not Qt Quick, and other objects, are left alone.
    void otherWindowsAreLeftAlone()
    {
        PlainWindow plain;
        send(&plain, QContextMenuEvent::Mouse, {0, 0});
        QCOMPARE(plain.seen, 1);
    }

private:
    QQmlEngine m_engine;
    QScopedPointer<QObject> m_root;
    CountingWindow m_window;
    Catcher m_catcher;
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc > 1 && qstrcmp(argv[1], "--unguarded") == 0) {
        QQuickWindow window;
        window.resize(200, 200);
        Catcher catcher;
        catcher.setParentItem(window.contentItem());
        send(&window, QContextMenuEvent::Mouse, {0, 0});
        std::printf("unguarded: no crash, this Qt is not affected\n");
        return 0;
    }
    ContextMenuGuardTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "contextmenuguard_test.moc"
