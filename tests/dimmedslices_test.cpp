// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Audit LW-40: the Pies settings preview dims the slices a live pie dims.
// A live pie records what it draws dimmed under its menu's id; a preview
// (recordDims off) reads it with dimmedSlices() and never replaces it.
// Driven through the built QML module, as hosts and the preview use it.

#include <QDir>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
// Music and Files are disabled with a reason, Volume is a dial its host
// cannot run (no controls), Loading is only busy, and a gap is a gap.
const QString live = uR"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "home", "label": "Home", "items": [
    {"id": "apps", "label": "Apps", "items": [
        {"id": "files", "label": "Files", "description": "No file manager is installed", "enabled": false, "action": {"type": "a"}},
        {"id": "app:org.kde.kcalc", "label": "KCalc", "action": {"type": "a"}}]},
    {"id": "music", "label": "Music", "description": "The music pie comes after release 1", "enabled": false, "action": {"type": "a"}},
    {"gap": true},
    {"id": "volume", "label": "Volume", "control": {"type": "dial", "binding": "output-volume"}},
    {"id": "loading", "label": "Loading", "busy": true, "action": {"type": "a"}},
    {"id": "power", "label": "Power", "action": {"type": "a"}}]}})"_s;
// What the Pies settings page draws: the same pie, its own slot ids, nothing dimmed.
const QString preview = uR"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "home", "label": "Home", "items": [
    {"id": "slot-0", "label": "Apps", "action": {"type": "preview"}},
    {"id": "slot-1", "label": "Music", "action": {"type": "preview"}}]}})"_s;
} // namespace

class DimmedSlicesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true); // never the maintainer's state
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/ticktockstaterc"_s);
        // Pies System Settings edits have a descriptor; only they are recorded.
        const QString pies = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/tick-tock/pies"_s;
        QVERIFY(QDir().mkpath(pies));
        for (const QString &id : {u"home"_s, u"timepiece-status"_s}) {
            QFile f(pies + u'/' + id + u".json"_s);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"({"format": "org.ticktock.pie-descriptor", "version": 1})");
        }
        m_engine.addImportPath(QStringLiteral(QML_IMPORT_DIR));
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import org.ticktock.pieengine
            QtObject {
                property PieController live: PieController { screen: Qt.rect(0, 0, 1280, 800) }
                property PieController preview: PieController { screen: Qt.rect(0, 0, 400, 400); recordDims: false; rememberZoom: false }
                function show(pie, json) { return pie.summonJson(json, 640, 400, PieController.NodeChain, false, false) }
            }
        )", QUrl(u"file:///dimmedslices_test.qml"_s));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString()));
        m_live = m_root->property("live").value<QObject *>();
        m_preview = m_root->property("preview").value<QObject *>();
        QVERIFY(m_live && m_preview);
    }

    void aPreviewDimsWhatTheLivePieDims()
    {
        QCOMPARE(dims(u"home"_s), QVariantMap()); // never shown: nothing known
        QVERIFY(show(m_live, live));
        const QVariantMap root{{u"music"_s, u"The music pie comes after release 1"_s}, {u"volume"_s, QString()}};
        QTRY_COMPARE(dims(u"home"_s), root);
        QCOMPARE(dims(u"home"_s, {u"apps"_s}), (QVariantMap{{u"files"_s, u"No file manager is installed"_s}}));
        QCOMPARE(dims(u"other"_s), QVariantMap());

        // Dimmed live while shown, as the Table's Resize: recorded too.
        bool ok = false;
        QMetaObject::invokeMethod(m_live, "setEnabled", Q_RETURN_ARG(bool, ok), Q_ARG(QStringList, {u"power"_s}), Q_ARG(bool, false));
        QVERIFY(ok);
        QTRY_VERIFY(dims(u"home"_s).contains(u"power"_s));
        QMetaObject::invokeMethod(m_live, "setEnabled", Q_RETURN_ARG(bool, ok), Q_ARG(QStringList, {u"power"_s}), Q_ARG(bool, true));
        QTRY_COMPARE(dims(u"home"_s), root);

        // The preview shows the same pie id with nothing dimmed: the live
        // record stays.
        QVERIFY(show(m_preview, preview));
        QTest::qWait(50);
        QCOMPARE(dims(u"home"_s), root);

        // Shown live again with nothing dimmed: the record follows.
        QString none = live;
        none.replace(u"\"enabled\": false, "_s, QString());
        none.replace(u"\"control\": {\"type\": \"dial\", \"binding\": \"output-volume\"}"_s, u"\"action\": {\"type\": \"a\"}"_s);
        QVERIFY(show(m_live, none));
        QTRY_COMPARE(dims(u"home"_s), QVariantMap());
        QCOMPARE(dims(u"home"_s, {u"apps"_s}), QVariantMap());
    }

    // A rehearsal (docs/one-pie.md) was never shown: it replaces no record.
    void aRehearsalIsNotRecorded()
    {
        QVERIFY(show(m_live, live));
        QTRY_VERIFY(!dims(u"home"_s).isEmpty());
        const QVariantMap before = dims(u"home"_s);
        QMetaObject::invokeMethod(m_live, "dismiss");
        m_live->setProperty("rehearsal", true);
        QVERIFY(show(m_live, preview)); // nothing dimmed: a live pie would clear the record
        QTest::qWait(100);
        QCOMPARE(dims(u"home"_s), before);
        QMetaObject::invokeMethod(m_live, "dismiss");
        m_live->setProperty("rehearsal", false);
        QVERIFY(show(m_live, preview));
        QTRY_COMPARE(dims(u"home"_s), QVariantMap()); // and a live pie does
        QMetaObject::invokeMethod(m_live, "dismiss");
    }

    // A host whose menu's root id is not the pie's id names it (pieId), as
    // The Timepiece's "status" menu is the pie "timepiece-status". A menu
    // with no descriptor (a context menu, a host's placeholder) is not
    // recorded.
    void recordedUnderThePieIdAndOnlyForPies()
    {
        QString status = live;
        status.replace(u"\"id\": \"home\""_s, u"\"id\": \"status\""_s);
        m_live->setProperty("pieId", u"timepiece-status"_s);
        QVERIFY(show(m_live, status));
        QTRY_VERIFY(dims(u"timepiece-status"_s).contains(u"music"_s));
        QCOMPARE(dims(u"status"_s), QVariantMap());

        m_live->setProperty("pieId", QString());
        QString other = live;
        other.replace(u"\"id\": \"home\""_s, u"\"id\": \"other\""_s);
        QVERIFY(show(m_live, other));
        QTest::qWait(50);
        QCOMPARE(dims(u"other"_s), QVariantMap());
    }

private:
    bool show(QObject *pie, const QString &json)
    {
        QVariant ok;
        QMetaObject::invokeMethod(m_root.data(), "show", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QVariant::fromValue(pie)), Q_ARG(QVariant, json));
        return ok.toBool();
    }
    QVariantMap dims(const QString &pieId, const QStringList &path = {})
    {
        QVariantMap out;
        QMetaObject::invokeMethod(m_preview, "dimmedSlices", Q_RETURN_ARG(QVariantMap, out), Q_ARG(QString, pieId), Q_ARG(QStringList, path));
        return out;
    }

    QQmlEngine m_engine;
    QScopedPointer<QObject> m_root;
    QObject *m_live = nullptr;
    QObject *m_preview = nullptr;
};

QTEST_MAIN(DimmedSlicesTest)
#include "dimmedslices_test.moc"
