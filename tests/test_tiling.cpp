#include <QApplication>
#include <QTest>
#include <QSignalSpy>
#include "../src/ui/TilingContainer.h"
#include "../src/ui/TerminalPane.h"
#include "../src/ui/TabManager.h"

using namespace NiceTerm;

class TestTiling : public QObject {
    Q_OBJECT
private slots:
    void testSinglePaneAndDuplication() {
        TilingContainer container;
        QCOMPARE(container.paneCount(), 0);

        SessionConfig cfg;
        cfg.name = "Test SSH";
        cfg.protocol = "Mock";

        auto pane1 = container.createAndAddPane(cfg);
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.activePane(), pane1);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Single);

        // Duplicate pane
        auto pane2 = container.duplicatePane(pane1);
        QVERIFY(pane2 != nullptr);
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(pane2->config().name, QString("Test SSH (Copy)"));
        QCOMPARE(container.activePane(), pane2);

        // Remove first pane
        container.removePane(pane1);
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.activePane(), pane2);
    }

    void testTilingMethods() {
        TilingContainer container;
        SessionConfig cfg;
        cfg.protocol = "Mock";

        container.createAndAddPane(cfg);
        container.createAndAddPane(cfg);
        container.createAndAddPane(cfg);
        container.createAndAddPane(cfg);
        QCOMPARE(container.paneCount(), 4);

        container.applyTilingMethod(TilingMethod::SplitVertical);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitVertical);

        container.applyTilingMethod(TilingMethod::Grid2x2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Grid2x2);

        container.applyTilingMethod(TilingMethod::OnePlusTwo);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::OnePlusTwo);
    }

    void testSplitResizingToHalf() {
        TilingContainer container;
        container.resize(1000, 600);

        SessionConfig cfg;
        cfg.name = "Original Pane";
        cfg.protocol = "Mock";

        auto pane1 = container.createAndAddPane(cfg);
        QCOMPARE(container.paneCount(), 1);

        // Split vertically side-by-side (orientation: Qt::Horizontal)
        auto pane2 = container.splitPane(pane1, Qt::Horizontal);
        QVERIFY(pane2 != nullptr);
        QCOMPARE(container.paneCount(), 2);

        auto rootSplitter = container.findChild<QSplitter*>();
        QVERIFY(rootSplitter != nullptr);
        QCOMPARE(rootSplitter->orientation(), Qt::Horizontal);

        QList<int> sizes = rootSplitter->sizes();
        QCOMPARE(sizes.size(), 2);
        // Both panes must be sized equally to half (within 2px handle/integer division delta)
        QVERIFY(qAbs(sizes[0] - sizes[1]) <= 2);
        QVERIFY(sizes[0] > 0);
        QVERIFY(sizes[1] > 0);

        // Split horizontally top-and-bottom (orientation: Qt::Vertical)
        container.applyTilingMethod(TilingMethod::SplitHorizontal);
        QCOMPARE(rootSplitter->orientation(), Qt::Vertical);

        sizes = rootSplitter->sizes();
        QCOMPARE(sizes.size(), 2);
        QVERIFY(qAbs(sizes[0] - sizes[1]) <= 2);
        QVERIFY(sizes[0] > 0);
        QVERIFY(sizes[1] > 0);
    }

    void testPaneCloseButton() {
        TilingContainer container;
        SessionConfig cfg1;
        cfg1.name = "Pane 1";
        cfg1.protocol = "Mock";

        SessionConfig cfg2;
        cfg2.name = "Pane 2";
        cfg2.protocol = "Mock";

        auto pane1 = container.createAndAddPane(cfg1);
        auto pane2 = container.createAndAddPane(cfg2);
        QCOMPARE(container.paneCount(), 2);

        // Verify pane close button exists
        QVERIFY(pane1->closeButton() != nullptr);
        QVERIFY(pane2->closeButton() != nullptr);

        // Click close button on pane1
        pane1->closeButton()->click();
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.activePane(), pane2);
    }

    void testTabCloseButton() {
        TabManager tabManager;
        QCOMPARE(tabManager.count(), 0);

        SessionConfig cfg1; cfg1.name = "Tab 1"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Tab 2"; cfg2.protocol = "Mock";
        SessionConfig cfg3; cfg3.name = "Tab 3"; cfg3.protocol = "Mock";

        tabManager.createTabWithSession(cfg1);
        tabManager.createTabWithSession(cfg2);
        tabManager.createTabWithSession(cfg3);
        QCOMPARE(tabManager.count(), 3);

        // Verify all 3 tabs have close buttons
        auto btn0 = tabManager.tabCloseButton(0);
        auto btn1 = tabManager.tabCloseButton(1);
        auto btn2 = tabManager.tabCloseButton(2);
        QVERIFY(btn0 != nullptr);
        QVERIFY(btn1 != nullptr);
        QVERIFY(btn2 != nullptr);

        // Click close button on middle tab (Tab 2)
        btn1->click();
        QCOMPARE(tabManager.count(), 2);
        QCOMPARE(tabManager.tabText(0), QString("Tab 1"));
        QCOMPARE(tabManager.tabText(1), QString("Tab 3"));

        // Remaining tabs still have functioning close buttons
        auto remainingBtn1 = tabManager.tabCloseButton(1);
        QVERIFY(remainingBtn1 != nullptr);
        remainingBtn1->click();
        QCOMPARE(tabManager.count(), 1);
        QCOMPARE(tabManager.tabText(0), QString("Tab 1"));
    }

    void testPaneHeaderStylingAndTransparency() {
        SessionConfig cfg;
        cfg.name = "My Test Pane";
        cfg.protocol = "SSH";

        TerminalPane pane(cfg);
        pane.resize(400, 200);
        pane.setActivePane(true);
        QVERIFY(pane.isActivePane());

        // Header widget exists and is 26px high
        auto header = pane.findChild<QWidget*>("paneHeader");
        QVERIFY(header != nullptr);
        QCOMPARE(header->height(), 26);

        // Icon and Title labels exist with translucent background attribute
        auto title = pane.findChild<QLabel*>("paneTitle");
        QVERIFY(title != nullptr);
        QCOMPARE(title->text(), QString("My Test Pane"));
        QVERIFY(title->testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(!title->autoFillBackground());

        auto icon = pane.findChild<QLabel*>("paneIcon");
        QVERIFY(icon != nullptr);
        QVERIFY(icon->testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(!icon->autoFillBackground());

        // Inactive pane state
        pane.setActivePane(false);
        QVERIFY(!pane.isActivePane());
    }
};

QTEST_MAIN(TestTiling)
#include "test_tiling.moc"

