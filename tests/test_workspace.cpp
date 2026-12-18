#include <QTest>
#include <QTemporaryDir>
#include "../src/core/ConfigManager.h"
#include "../src/core/WorkspaceConfig.h"
#include "../src/ui/TabManager.h"

using namespace NiceTerm;

class TestWorkspace : public QObject {
    Q_OBJECT
private slots:
    void testExportRestoreAndPersistence() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString sessionsPath = tempDir.filePath("sessions_ws.json");

        TabManager tm;
        SessionConfig s1;
        s1.name = "Mock Left";
        s1.protocol = "Mock";
        auto tab1 = tm.createTabWithSession(s1);
        QVERIFY(tab1 != nullptr);
        auto pane1 = tab1->activePane();
        QVERIFY(pane1 != nullptr);
        auto pane2 = tab1->splitPane(pane1, Qt::Horizontal);
        QVERIFY(pane2 != nullptr);

        SessionConfig s2;
        s2.name = "Mock Tab 2";
        s2.protocol = "Mock";
        auto tab2 = tm.createTabWithSession(s2);
        QVERIFY(tab2 != nullptr);
        tm.renameTab(0, "My Custom Dev Tab");
        QCOMPARE(tm.tabText(0), QString("My Custom Dev Tab"));

        WorkspaceConfig ws = tm.exportWorkspace("Dev Layout");
        QCOMPARE(ws.name, QString("Dev Layout"));
        QCOMPARE(ws.tabs.size(), 2);
        QCOMPARE(ws.totalPaneCount(), 3);
        QCOMPARE(ws.activeTabIndex, 1);

        ConfigManager mgr;
        QVERIFY(mgr.createNewSessionFile(sessionsPath, "ws-pass"));
        mgr.addOrUpdateWorkspace(ws);
        QVERIFY(mgr.save(sessionsPath, "ws-pass"));

        ConfigManager loaded;
        QVERIFY(loaded.load(sessionsPath, "ws-pass"));
        QCOMPARE(loaded.workspaces().size(), 1);
        WorkspaceConfig restoredWs = loaded.getWorkspace(ws.id);
        QCOMPARE(restoredWs.name, QString("Dev Layout"));
        QCOMPARE(restoredWs.tabs.size(), 2);
        QCOMPARE(restoredWs.totalPaneCount(), 3);

        TabManager tm2;
        tm2.restoreWorkspace(restoredWs);
        QCOMPARE(tm2.count(), 2);
        QCOMPARE(tm2.currentIndex(), 1);
        auto rTab1 = qobject_cast<TilingContainer*>(tm2.widget(0));
        QVERIFY(rTab1 != nullptr);
        QCOMPARE(rTab1->paneCount(), 2);
        QCOMPARE(tm2.tabText(0), QString("My Custom Dev Tab"));
        tm2.updateTabHeader(0);
        QCOMPARE(tm2.tabText(0), QString("My Custom Dev Tab"));
        auto rTab2 = qobject_cast<TilingContainer*>(tm2.widget(1));
        QVERIFY(rTab2 != nullptr);
        QCOMPARE(rTab2->paneCount(), 1);
    }
};

QTEST_MAIN(TestWorkspace)
#include "test_workspace.moc"
