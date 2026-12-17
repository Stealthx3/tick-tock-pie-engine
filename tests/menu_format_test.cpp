// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "menuformat.h"
#include "testmenus.h"

#include <QFile>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QTest>

using namespace ticktock::pieengine;

class MenuFormatTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void kindRoundTrip()
    {
        const std::string json = R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "Dolphin", "icon": "org.kde.dolphin", "kind": "app", "action": {"type": "t"}},
            {"id": "b", "label": "B", "kind": "planet", "action": {"type": "t"}},
            {"id": "c", "label": "C", "action": {"type": "t"}}]}})";
        const MenuReadResult r = readMenu(json);
        QVERIFY(r.menu);
        QCOMPARE(r.warnings.size(), 1u); // "planet"
        QCOMPARE(r.menu->root.items[0].kind, std::string("app"));
        QCOMPARE(r.menu->root.items[2].kind, std::string());
        QCOMPARE(readMenu(writeMenu(*r.menu)).menu, r.menu);
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "kind": true, "action": {"type": "t"}}]}})").menu);
    }

    // An item names the app it starts (appId), so a look can find the
    // theme's icon for an app whose icon name says nothing ("printer").
    void appIdRoundTrip()
    {
        const std::string json = R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "appId": "org.example.Root", "items": [
            {"id": "a", "label": "Printers", "icon": "printer", "appId": "org.example.Printers.desktop", "action": {"type": "t"}},
            {"id": "b", "label": "Kate", "icon": "org.example.Kate", "kind": "app", "appId": "org.example.Kate", "action": {"type": "t"}},
            {"id": "c", "label": "C", "action": {"type": "t"}}]}})";
        const MenuReadResult r = readMenu(json);
        QVERIFY(r.menu);
        QCOMPARE(r.warnings.size(), 0u);
        QCOMPARE(r.menu->root.appId, std::string("org.example.Root"));
        QCOMPARE(r.menu->root.items[0].appId, std::string("org.example.Printers.desktop")); // kept as given
        QCOMPARE(r.menu->root.items[0].kind, std::string()); // independent of kind
        QCOMPARE(r.menu->root.items[1].appId, std::string("org.example.Kate"));
        QCOMPARE(r.menu->root.items[2].appId, std::string());
        const std::string written = writeMenu(*r.menu);
        QCOMPARE(readMenu(written).menu, r.menu);
        QCOMPARE(QString::fromStdString(written).count(QStringLiteral("\"appId\"")), 3); // none for "c"
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "appId": 7, "action": {"type": "t"}}]}})").menu);
    }

    // Separators, sections and radio options as items of their own (rules
    // 2.25, 2.42), for the themed list.
    void separatorsSectionsAndRadios()
    {
        const std::string json = R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "action": {"type": "t"}},
            {"id": "b", "label": "B", "separator": true, "action": {"type": "t"}},
            {"id": "icons", "label": "Icons", "section": "View", "radio": true, "checked": true, "action": {"type": "t"}},
            {"id": "details", "label": "Details", "radio": true, "action": {"type": "t"}}]}})";
        const MenuReadResult r = readMenu(json);
        QVERIFY(r.menu);
        QCOMPARE(r.warnings.size(), 0u);
        const auto &items = r.menu->root.items;
        QVERIFY(!items[0].startsSeparator());
        QVERIFY(items[1].separator && items[1].startsSeparator());
        QCOMPARE(items[2].section, std::string("View"));
        QVERIFY(items[2].startsSeparator() && items[2].radio && items[2].checked);
        QVERIFY(items[3].radio && !items[3].checked && !items[3].startsSeparator());
        QCOMPARE(readMenu(writeMenu(*r.menu)).menu, r.menu);
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "separator": "yes", "action": {"type": "t"}}]}})").menu);
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "section": 3, "action": {"type": "t"}}]}})").menu);
        // A radio option is a plain slice.
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "radio": true, "control": {"type": "flip"}, "action": {"type": "t"}}]}})").menu);
        // A version 1 reader of these keys warns and skips them.
        const MenuReadResult v1 = readMenu(R"({"format": "org.ticktock.menu", "version": 1, "menu": {"id": "r", "label": "R", "items": [
            {"id": "a", "label": "A", "separator": true, "action": {"type": "t"}}]}})");
        QVERIFY(v1.menu);
        QCOMPARE(v1.warnings.size(), 1u);
        QVERIFY(!v1.menu->root.items[0].separator);
    }

    void formLayoutsRoundTrip()
    {
        const std::string json = R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "home", "label": "Home",
            "layouts": {"fan": ["item:b", "empty", "item:a"], "corner": ["item:a"], "spiral": []},
            "items": [{"id": "a", "label": "A", "action": {"type": "t"}}, {"id": "b", "label": "B", "action": {"type": "t"}}]}})";
        const MenuReadResult r = readMenu(json);
        QVERIFY(r.menu);
        QCOMPARE(r.warnings.size(), 1u); // "spiral"
        QCOMPARE(*r.menu->root.layouts.fan, (std::vector<std::string>{"item:b", "empty", "item:a"}));
        QCOMPARE(*r.menu->root.layouts.corner, (std::vector<std::string>{"item:a"}));
        QCOMPARE(readMenu(writeMenu(*r.menu)).menu, r.menu);
        QVERIFY(!readMenu(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "h", "label": "H", "layouts": {"fan": [1]},
            "items": [{"id": "a", "label": "A", "action": {"type": "t"}}]}})").menu);
    }

    // Owners' helper: the stored order, else the descriptor's default, for
    // each form; submenus by their dotted key.
    // The person's icons ([Icons][<pie id>], tick-tock-themes): by item id,
    // the whole entry for an app slot, a submenu under its dotted key; the
    // other items keep their own icon.
    void applyPieLayoutsSetsIconOverrides()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rc = dir.filePath(QStringLiteral("ticktockrc"));
        QFile f(rc);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Icons][home]\nsettings=preferences-system-symbolic\napp:org.kde.dolphin=/usr/share/pixmaps/my\\sicon.png\n"
                "\n[Icons][home.sub]\nx0=starred\n\n[Icons][other]\nfiles=nope\n\n[Layouts]\nhome@fan=item:settings\n");
        f.close();
        Menu menu;
        menu.root.id = "home";
        menu.root.label = "Home";
        MenuItem settings, dolphin, files, sub;
        settings.id = "settings";
        settings.label = "Settings";
        settings.icon = "configure";
        settings.action.type = "t";
        dolphin.id = "app:org.kde.dolphin";
        dolphin.label = "Dolphin";
        dolphin.icon = "org.kde.dolphin";
        dolphin.kind = "app";
        dolphin.action.type = "t";
        files = settings;
        files.id = "files";
        files.icon = "folder";
        sub.id = "sub";
        sub.label = "Sub";
        sub.items = testmenus::leaves("x", 2);
        sub.items[1].icon = "own";
        menu.root.items = {settings, dolphin, files, sub};
        applyPieLayouts(menu, "home", rc.toStdString(), dir.filePath(QStringLiteral("none.json")).toStdString());
        QCOMPARE(menu.root.items[0].icon, std::string("preferences-system-symbolic")); // a top-level item
        QCOMPARE(menu.root.items[1].icon, std::string("/usr/share/pixmaps/my icon.png")); // an app slot, by its entry; a path
        QCOMPARE(menu.root.items[2].icon, std::string("folder")); // no key: its own
        QCOMPARE(menu.root.items[3].items[0].icon, std::string("starred")); // a submenu item
        QCOMPARE(menu.root.items[3].items[1].icon, std::string("own"));
        QCOMPARE(*menu.root.layouts.fan, std::vector<std::string>{"item:settings"}); // layouts still read
    }

    // TH-32 (the maintainer, 2026-12-08): a pie emptied in the Pies settings
    // page (every slot "empty") falls back to its default contents, and the
    // log says so. For the full pie's order (pieLayout()) and for the fan
    // and corner lists (applyPieLayouts()).
    void emptiedPieFallsBackToItsDefault()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rc = dir.filePath(QStringLiteral("ticktockrc"));
        const QString descriptor = dir.filePath(QStringLiteral("file.json"));
        QFile f(rc);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Layouts]\nfile=empty,empty,empty\nfile@corner=empty,empty,empty,empty,empty,empty,empty,empty\nfile@fan=item:b,empty\n");
        f.close();
        QFile d(descriptor);
        QVERIFY(d.open(QIODevice::WriteOnly));
        d.write(R"({"format": "org.ticktock.pie-descriptor", "version": 1, "id": "file", "layout": ["item:a", "item:b"], "layoutCorner": ["item:b", "item:a"]})");
        d.close();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("\\[Layouts\\] file places no slice")));
        QCOMPARE(pieLayout("file", rc.toStdString(), descriptor.toStdString()), (std::vector<std::string>{"item:a", "item:b"}));
        Menu menu = testmenus::flat(2);
        menu.root.id = "file";
        menu.root.items[0].id = "a";
        menu.root.items[1].id = "b";
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("file@corner places no slice")));
        applyPieLayouts(menu, "file", rc.toStdString(), descriptor.toStdString());
        QCOMPARE(*menu.root.layouts.corner, (std::vector<std::string>{"item:b", "item:a"})); // the default, not eight gaps
        QCOMPARE(*menu.root.layouts.fan, (std::vector<std::string>{"item:b", "empty"})); // a list that places a slice is kept
        // A stored order that places a slice is the person's, as before.
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("[Layouts]\nfile=item:b,empty\n");
        f.close();
        QCOMPARE(pieLayout("file", rc.toStdString(), descriptor.toStdString()), (std::vector<std::string>{"item:b", "empty"}));
        // Neither stored nor described: empty.
        QVERIFY(pieLayout("none", rc.toStdString(), dir.filePath(QStringLiteral("none.json")).toStdString()).empty());
    }

    void applyPieLayoutsReadsSettingsAndDescriptor()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rc = dir.filePath(QStringLiteral("ticktockrc"));
        const QString descriptor = dir.filePath(QStringLiteral("home.json"));
        QFile f(rc);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[General]\nhome@fan=item:nope\n\n[Layouts]\nhome=item:a,item:b\nhome@fan=item:b,empty,item:a\n"
                "home.sub@corner=item:y\\,z,item:x\nhome@corner[de]=item:a\n");
        f.close();
        QFile d(descriptor);
        QVERIFY(d.open(QIODevice::WriteOnly));
        d.write(R"({"format": "org.ticktock.pie-descriptor", "version": 1, "id": "home", "layoutFan": ["item:a"], "layoutCorner": ["item:b", "item:a"]})");
        d.close();
        Menu menu = testmenus::flat(2);
        menu.root.id = "home";
        MenuItem sub;
        sub.id = "sub";
        sub.label = "Sub";
        sub.items = testmenus::leaves("x", 1);
        menu.root.items.push_back(sub);
        applyPieLayouts(menu, "home", rc.toStdString(), descriptor.toStdString());
        QCOMPARE(*menu.root.layouts.fan, (std::vector<std::string>{"item:b", "empty", "item:a"})); // stored wins
        QCOMPARE(*menu.root.layouts.corner, (std::vector<std::string>{"item:b", "item:a"})); // the descriptor's
        QVERIFY(!menu.root.items[2].layouts.fan); // nothing stored, and descriptors are for the root
        QCOMPARE(*menu.root.items[2].layouts.corner, (std::vector<std::string>{"item:y,z", "item:x"}));
        // Nothing anywhere: nothing set, so the engine uses the items' order.
        Menu plain = testmenus::flat(2);
        applyPieLayouts(plain, "flat", dir.filePath(QStringLiteral("none")).toStdString(), dir.filePath(QStringLiteral("none.json")).toStdString());
        QVERIFY(!plain.root.layouts.fan && !plain.root.layouts.corner);
    }

    void roundTrip()
    {
        Menu menu = testmenus::deep(3, 2);
        menu.root.items[1].enabled = false;
        menu.root.items[0].items[2].shortcut = "Ctrl+X";
        menu.root.items[0].items[2].icon = "edit-cut";
        menu.root.items[0].items[2].description = "Line of metadata";
        const MenuReadResult r = readMenu(writeMenu(menu));
        QVERIFY2(r.errors.empty(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.menu.has_value());
        QVERIFY(*r.menu == menu);
    }

    void minimalDocument()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":1,
            "menu":{"id":"m","label":"M","items":[{"id":"a","label":"A"}]}})");
        QVERIFY(r.errors.empty());
        QCOMPARE(r.menu->root.items.size(), 1u);
        QVERIFY(r.menu->root.items[0].enabled);
    }

    void documentedExampleReads()
    {
        // docs/menu-model.md ships this file as its example.
        QFile f(QStringLiteral(EXAMPLE_MENU));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const MenuReadResult r = readMenu(f.readAll().toStdString());
        QVERIFY2(r.errors.empty(), r.errors.empty() ? "" : r.errors.front().c_str());
        QVERIFY(r.warnings.empty());
    }

    void rejects_data()
    {
        QTest::addColumn<QString>("json");
        QTest::addColumn<QString>("message");
        QTest::newRow("not json") << "{" << "not valid JSON";
        QTest::newRow("wrong format") << R"({"format":"x","version":1,"menu":{}})" << "not a menu document";
        QTest::newRow("newer version") << R"({"format":"org.ticktock.menu","version":3,"menu":{"id":"m","label":"M"}})" << "newer than this reader";
        QTest::newRow("bad version") << R"({"format":"org.ticktock.menu","version":1.5,"menu":{"id":"m","label":"M"}})" << "whole number";
        QTest::newRow("no id") << R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"m","label":"M","items":[{"label":"A"}]}})" << "has no id";
        QTest::newRow("duplicate ids")
            << R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"m","label":"M","items":[{"id":"a","label":"A"},{"id":"a","label":"B"}]}})"
            << "id used twice";
        QTest::newRow("submenu with action")
            << R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"m","label":"M","items":[{"id":"a","label":"A","action":{"type":"t"},"items":[{"id":"b","label":"B"}]}]}})"
            << "cannot also have an action";
        QTest::newRow("enabled not bool")
            << R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"m","label":"M","items":[{"id":"a","label":"A","enabled":"no"}]}})" << "true or false";
    }

    void rejects()
    {
        QFETCH(QString, json);
        QFETCH(QString, message);
        const MenuReadResult r = readMenu(json.toStdString());
        QVERIFY(!r.menu);
        QVERIFY(!r.errors.empty());
        bool found = false;
        for (const std::string &e : r.errors) {
            found |= QString::fromStdString(e).contains(message);
        }
        QVERIFY2(found, r.errors.front().c_str());
    }

    void unknownKeysWarnButRead()
    {
        const MenuReadResult r = readMenu(R"({"format":"org.ticktock.menu","version":1,
            "menu":{"id":"m","label":"M","future":1,"items":[{"id":"a","label":"A","color":"red"}]}})");
        QVERIFY(r.menu.has_value());
        QCOMPARE(r.warnings.size(), 2u);
    }
};

QTEST_GUILESS_MAIN(MenuFormatTest)
#include "menu_format_test.moc"
