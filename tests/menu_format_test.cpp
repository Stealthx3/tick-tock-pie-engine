// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "menuformat.h"
#include "testmenus.h"

#include <QFile>
#include <QTest>

using namespace ticktock::pieengine;

class MenuFormatTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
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
        QTest::newRow("newer version") << R"({"format":"org.ticktock.menu","version":2,"menu":{"id":"m","label":"M"}})" << "newer than this reader";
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
