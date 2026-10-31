#include <QApplication>
#include <QTest>
#include <QSignalSpy>
#include <QMimeData>
#include <QDropEvent>
#include <QDataStream>
#include "../src/ui/TilingContainer.h"
#include "../src/ui/TerminalPane.h"
#include "../src/ui/TabManager.h"
#include "../src/ui/NiceTabBar.h"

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

        // Title label exists with clean styling
        auto title = pane.findChild<QLabel*>("paneTitle");
        QVERIFY(title != nullptr);
        QCOMPARE(title->text(), QString("My Test Pane"));
        QVERIFY(title->testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(!title->autoFillBackground());

        // Verify paneIcon (>_) and 2FA button clutter are removed from header
        auto icon = pane.findChild<QLabel*>("paneIcon");
        QVERIFY(icon == nullptr);

        // Inactive pane state
        pane.setActivePane(false);
        QVERIFY(!pane.isActivePane());
    }

    void testNonDestructivePaneDetachment() {
        TilingContainer container;
        SessionConfig cfg1; cfg1.name = "Pane 1"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Pane 2"; cfg2.protocol = "Mock";

        auto pane1 = container.createAndAddPane(cfg1);
        auto pane2 = container.createAndAddPane(cfg2);
        QCOMPARE(container.paneCount(), 2);
        QVERIFY(pane1->backend()->isConnected());
        QVERIFY(pane2->backend()->isConnected());

        // Detach pane1 without disconnecting or deleting
        container.detachPane(pane1);
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.activePane(), pane2);

        // Verify pane1 is still valid and its backend remains connected
        QVERIFY(pane1 != nullptr);
        QVERIFY(pane1->backend() != nullptr);
        QVERIFY(pane1->backend()->isConnected());
        QCOMPARE(pane1->config().name, QString("Pane 1"));

        delete pane1;
    }

    void testDropZoneCalculationAndRect() {
        TilingContainer container;
        container.resize(1000, 600);

        // Left edge
        DropZone zLeft = container.calculateDropZone(QPoint(50, 300));
        QCOMPARE(zLeft, DropZone::Left);
        QRect rLeft = container.calculateDropRect(zLeft);
        QCOMPARE(rLeft, QRect(0, 0, 500, 600));

        // Right edge
        DropZone zRight = container.calculateDropZone(QPoint(950, 300));
        QCOMPARE(zRight, DropZone::Right);
        QRect rRight = container.calculateDropRect(zRight);
        QCOMPARE(rRight, QRect(500, 0, 500, 600));

        // Top edge
        DropZone zTop = container.calculateDropZone(QPoint(500, 50));
        QCOMPARE(zTop, DropZone::Top);
        QRect rTop = container.calculateDropRect(zTop);
        QCOMPARE(rTop, QRect(0, 0, 1000, 300));

        // Bottom edge
        DropZone zBottom = container.calculateDropZone(QPoint(500, 550));
        QCOMPARE(zBottom, DropZone::Bottom);
        QRect rBottom = container.calculateDropRect(zBottom);
        QCOMPARE(rBottom, QRect(0, 300, 1000, 300));

        // Center
        DropZone zCenter = container.calculateDropZone(QPoint(500, 300));
        QCOMPARE(zCenter, DropZone::Center);
        QRect rCenter = container.calculateDropRect(zCenter);
        QCOMPARE(rCenter, QRect(0, 0, 1000, 600));
    }

    void testTabClubbingSplitVertical() {
        TabManager tabManager;
        SessionConfig cfg1; cfg1.name = "Alpha"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Beta"; cfg2.protocol = "Mock";

        auto c1 = tabManager.createTabWithSession(cfg1);
        auto c2 = tabManager.createTabWithSession(cfg2);
        tabManager.show();
        QCOMPARE(tabManager.count(), 2);

        auto pane1 = c1->panes().first();
        auto pane2 = c2->panes().first();
        QVERIFY(pane1->backend()->isConnected());
        QVERIFY(pane2->backend()->isConnected());

        // Club Tab 2 into Tab 1 on the Right
        tabManager.clubTabs(1, 0, DropZone::Right);

        // Tab count should now be 1
        QCOMPARE(tabManager.count(), 1);
        auto mergedContainer = tabManager.activeContainer();
        QCOMPARE(mergedContainer->paneCount(), 2);
        QCOMPARE(mergedContainer->currentTilingMethod(), TilingMethod::SplitVertical);

        // Both live sessions must still be connected
        QVERIFY(pane1->backend()->isConnected());
        QVERIFY(pane2->backend()->isConnected());

        // Both panes must be visible and properly ordered
        QVERIFY(!pane1->isHidden());
        QVERIFY(!pane2->isHidden());
        QCOMPARE(mergedContainer->panes().at(0), pane1);
        QCOMPARE(mergedContainer->panes().at(1), pane2);

        // Tab header must indicate multiple sessions
        QVERIFY(tabManager.tabText(0).contains("Beta") || tabManager.tabText(0).contains("Alpha"));
        QVERIFY(tabManager.tabText(0).contains("(+1)"));
    }

    void testTabClubbingSplitHorizontal() {
        TabManager tabManager;
        SessionConfig cfg1; cfg1.name = "TopPane"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "BottomPane"; cfg2.protocol = "Mock";

        tabManager.createTabWithSession(cfg1);
        tabManager.createTabWithSession(cfg2);
        QCOMPARE(tabManager.count(), 2);

        // Club Tab 2 into Tab 1 on the Bottom
        tabManager.clubTabs(1, 0, DropZone::Bottom);

        QCOMPARE(tabManager.count(), 1);
        auto container = tabManager.activeContainer();
        QCOMPARE(container->paneCount(), 2);
        QCOMPARE(container->currentTilingMethod(), TilingMethod::SplitHorizontal);

        auto rootSplitter = container->findChild<QSplitter*>();
        QVERIFY(rootSplitter != nullptr);
        QCOMPARE(rootSplitter->orientation(), Qt::Vertical);
    }

    void testTabClubbingStickyLayouts() {
        TilingContainer container;
        SessionConfig cfg; cfg.protocol = "Mock";

        container.createAndAddPane(cfg);
        container.createAndAddPane(cfg);
        container.applyTilingMethod(TilingMethod::Grid2x2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Grid2x2);

        // Add 3rd and 4th panes; layout stays strictly Grid2x2
        container.createAndAddPane(cfg);
        container.createAndAddPane(cfg);
        QCOMPARE(container.paneCount(), 4);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Grid2x2);

        for (auto p : container.panes()) {
            QVERIFY(!p->isHidden());
        }

        // Apply OnePlusTwo layout
        container.applyTilingMethod(TilingMethod::OnePlusTwo);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::OnePlusTwo);
        for (auto p : container.panes()) {
            QVERIFY(!p->isHidden());
        }
    }

    void testDetachPaneToNewTab() {
        TabManager tabManager;
        SessionConfig cfg1; cfg1.name = "ServerA"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "ServerB"; cfg2.protocol = "Mock";

        auto c1 = tabManager.createTabWithSession(cfg1);
        auto pane2 = c1->createAndAddPane(cfg2);
        QCOMPARE(tabManager.count(), 1);
        QCOMPARE(c1->paneCount(), 2);

        // Pop pane2 out into its own new tab
        auto newContainer = tabManager.detachPaneToNewTab(pane2);
        QVERIFY(newContainer != nullptr);
        QCOMPARE(tabManager.count(), 2);
        QCOMPARE(c1->paneCount(), 1);
        QCOMPARE(newContainer->paneCount(), 1);
        QCOMPARE(newContainer->panes().first(), pane2);

        // Tab titles should now be individual
        QCOMPARE(tabManager.tabText(0), QString("ServerA"));
        QCOMPARE(tabManager.tabText(1), QString("ServerB"));
        QVERIFY(pane2->backend()->isConnected());
    }

    void testLayoutStickingOnPaneClose() {
        TilingContainer container;
        SessionConfig cfg; cfg.protocol = "Mock";

        auto p1 = container.createAndAddPane(cfg);
        auto p2 = container.createAndAddPane(cfg);
        auto p3 = container.createAndAddPane(cfg);
        container.applyTilingMethod(TilingMethod::SplitVertical);
        QCOMPARE(container.paneCount(), 3);

        // Close middle pane p2
        container.removePane(p2);
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitVertical);
        QVERIFY(!p1->isHidden());
        QVERIFY(!p3->isHidden());

        // Close p3; p1 seamlessly expands to single
        container.removePane(p3);
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Single);
        QVERIFY(!p1->isHidden());
    }

    void testViewportDropSameContainerClubsWithAdjacentTab() {
        TabManager tabManager;
        tabManager.resize(800, 600);
        SessionConfig cfg1; cfg1.name = "TabA"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "TabB"; cfg2.protocol = "Mock";

        auto c1 = tabManager.createTabWithSession(cfg1);
        auto c2 = tabManager.createTabWithSession(cfg2);
        tabManager.show();
        QCOMPARE(tabManager.count(), 2);

        tabManager.setCurrentIndex(1);
        QCOMPARE(tabManager.currentIndex(), 1);

        // Simulate dragging Tab 1 straight down into the viewport on the right half
        QMimeData mime;
        QByteArray data;
        QDataStream ds(&data, QIODevice::WriteOnly);
        ds << 1 << reinterpret_cast<quintptr>(c2);
        mime.setData("application/x-niceterm-tab", data);

        // Position at (700, 300) which is in the right 30% of an 800-wide widget
        c2->resize(800, 600);
        QDropEvent dropEv(QPointF(700, 300), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        c2->handleDrop(&dropEv);

        // Tab count must now be 1
        QCOMPARE(tabManager.count(), 1);
        auto activeContainer = tabManager.activeContainer();
        QCOMPARE(activeContainer, c1);
        QCOMPARE(activeContainer->paneCount(), 2);
        QCOMPARE(activeContainer->currentTilingMethod(), TilingMethod::SplitVertical);
    }

    void testTabBarDropCenterClubsAndEdgeReorders() {
        // Test 1: Drop on center of Tab 0 -> Club
        {
            TabManager tabManager;
            SessionConfig cfg1; cfg1.name = "Tab1"; cfg1.protocol = "Mock";
            SessionConfig cfg2; cfg2.name = "Tab2"; cfg2.protocol = "Mock";

            tabManager.createTabWithSession(cfg1);
            tabManager.createTabWithSession(cfg2);
            tabManager.show();
            QCOMPARE(tabManager.count(), 2);

            auto tb = qobject_cast<NiceTabBar*>(tabManager.tabBar());
            QVERIFY(tb != nullptr);

            QMimeData mime;
            QByteArray data;
            QDataStream ds(&data, QIODevice::WriteOnly);
            ds << 1 << reinterpret_cast<quintptr>(tabManager.widget(1));
            mime.setData("application/x-niceterm-tab", data);

            // Center of Tab 0
            QRect tr0 = tb->tabRect(0);
            QPoint centerPt = tr0.isValid() && !tr0.isEmpty() ? tr0.center() : QPoint(40, 15);
            QDropEvent dropEv(centerPt, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            tb->handleDrop(&dropEv);

            // Must club into 1 tab
            QCOMPARE(tabManager.count(), 1);
            QCOMPARE(tabManager.activeContainer()->paneCount(), 2);
        }

        // Test 2: Drop on edge of Tab 0 -> Reorder
        {
            TabManager tabManager;
            SessionConfig cfg1; cfg1.name = "Tab1"; cfg1.protocol = "Mock";
            SessionConfig cfg2; cfg2.name = "Tab2"; cfg2.protocol = "Mock";

            tabManager.createTabWithSession(cfg1);
            tabManager.createTabWithSession(cfg2);
            tabManager.show();
            QCOMPARE(tabManager.count(), 2);

            auto tb = qobject_cast<NiceTabBar*>(tabManager.tabBar());
            QVERIFY(tb != nullptr);

            QMimeData mime;
            QByteArray data;
            QDataStream ds(&data, QIODevice::WriteOnly);
            ds << 1 << reinterpret_cast<quintptr>(tabManager.widget(1));
            mime.setData("application/x-niceterm-tab", data);

            // Left edge of Tab 0 (e.g. 5px from left edge)
            QRect tr0 = tb->tabRect(0);
            QPoint edgePt = tr0.isValid() && !tr0.isEmpty() ? QPoint(tr0.left() + 5, tr0.center().y()) : QPoint(5, 15);
            QDropEvent dropEv(edgePt, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            tb->handleDrop(&dropEv);

            // Must NOT club; reorders tabs
            QCOMPARE(tabManager.count(), 2);
            QCOMPARE(tabManager.tabText(0), QString("Tab2"));
            QCOMPARE(tabManager.tabText(1), QString("Tab1"));
        }
    }

    void testPaneDragToSplitHorizontalInSameContainer() {
        TilingContainer container;
        container.resize(800, 600);
        SessionConfig cfg1; cfg1.name = "Pane1"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Pane2"; cfg2.protocol = "Mock";

        auto p1 = container.createAndAddPane(cfg1);
        auto p2 = container.createAndAddPane(cfg2);
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitVertical);

        // Drag p2 to the bottom drop zone (e.g. y = 550)
        QMimeData mime;
        QByteArray data;
        QDataStream ds(&data, QIODevice::WriteOnly);
        ds << reinterpret_cast<quintptr>(p2);
        mime.setData("application/x-niceterm-pane", data);

        QDropEvent dropEv(QPointF(400, 550), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        container.handleDrop(&dropEv);

        // Still 2 panes, but layout switched to SplitHorizontal!
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitHorizontal);
        auto rootSplitter = container.findChild<QSplitter*>();
        QVERIFY(rootSplitter != nullptr);
        QCOMPARE(rootSplitter->orientation(), Qt::Vertical);
    }

    void testFreeTilingNestedSplits() {
        TilingContainer container;
        container.resize(1000, 600);
        SessionConfig cfg; cfg.protocol = "Mock";

        auto p1 = container.createAndAddPane(cfg);
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Single);

        // Split p1 horizontally (side-by-side columns)
        auto p2 = container.splitPane(p1, Qt::Horizontal);
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitVertical);

        // Split p2 vertically (top and bottom rows on the right side)
        auto p3 = container.splitPane(p2, Qt::Vertical);
        QCOMPARE(container.paneCount(), 3);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Custom);

        // Verify that p1's parent is the root horizontal splitter
        auto rootSplitter = container.findChild<QSplitter*>();
        QVERIFY(rootSplitter != nullptr);
        QCOMPARE(rootSplitter->orientation(), Qt::Horizontal);
        QCOMPARE(p1->parentWidget(), rootSplitter);

        // Verify that p2 and p3 are inside a nested vertical splitter
        auto nestedSplitter = qobject_cast<QSplitter*>(p2->parentWidget());
        QVERIFY(nestedSplitter != nullptr);
        QVERIFY(nestedSplitter != rootSplitter);
        QCOMPARE(nestedSplitter->orientation(), Qt::Vertical);
        QCOMPARE(p3->parentWidget(), nestedSplitter);
        QCOMPARE(nestedSplitter->count(), 2);

        // Split p3 horizontally inside the nested branch
        auto p4 = container.splitPane(p3, Qt::Horizontal);
        QCOMPARE(container.paneCount(), 4);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Custom);
        QVERIFY(p4 != nullptr);

        // All 4 panes are visible and connected
        for (auto p : container.panes()) {
            QVERIFY(!p->isHidden());
            QVERIFY(p->backend()->isConnected());
        }
    }

    void testFreeTilingTreeSimplification() {
        TilingContainer container;
        container.resize(1000, 600);
        SessionConfig cfg; cfg.protocol = "Mock";

        auto p1 = container.createAndAddPane(cfg);
        auto p2 = container.splitPane(p1, Qt::Horizontal);
        auto p3 = container.splitPane(p2, Qt::Vertical);
        auto p4 = container.splitPane(p3, Qt::Horizontal);
        QCOMPARE(container.paneCount(), 4);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Custom);

        // Detach p4 -> p3 becomes sole child in its splitter, collapsing it
        container.detachPane(p4);
        delete p4;
        QCOMPARE(container.paneCount(), 3);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Custom);

        // Detach p3 -> nested vertical splitter collapses, leaving p2 directly in root
        container.detachPane(p3);
        delete p3;
        QCOMPARE(container.paneCount(), 2);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::SplitVertical);

        auto rootSplitter = container.findChild<QSplitter*>();
        QVERIFY(rootSplitter != nullptr);
        QCOMPARE(p1->parentWidget(), rootSplitter);
        QCOMPARE(p2->parentWidget(), rootSplitter);

        // Detach p2 -> p1 expands to 100% of container
        container.detachPane(p2);
        delete p2;
        QCOMPARE(container.paneCount(), 1);
        QCOMPARE(container.currentTilingMethod(), TilingMethod::Single);
        QCOMPARE(p1->parentWidget(), rootSplitter);
        QCOMPARE(rootSplitter->count(), 1);
    }

    void testPaneDropOnTabManagerEmptySpaceDetachesToNewTab() {
        TabManager tabManager;
        tabManager.resize(800, 600);
        SessionConfig cfg1; cfg1.name = "Alpha"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Beta"; cfg2.protocol = "Mock";

        auto c1 = tabManager.createTabWithSession(cfg1);
        auto p2 = c1->createAndAddPane(cfg2);
        tabManager.show();
        QCOMPARE(tabManager.count(), 1);
        QCOMPARE(c1->paneCount(), 2);

        QMimeData mime;
        QByteArray data;
        QDataStream ds(&data, QIODevice::WriteOnly);
        ds << reinterpret_cast<quintptr>(p2);
        mime.setData("application/x-niceterm-pane", data);

        // Drop on empty tab bar space to the right of tabs (e.g. at x = 500, y = 15)
        QDropEvent dropEv(QPointF(500, 15), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        tabManager.handleDrop(&dropEv);

        // Should now have 2 separate tabs!
        QCOMPARE(tabManager.count(), 2);
        QCOMPARE(c1->paneCount(), 1);
        auto c2 = tabManager.activeContainer();
        QCOMPARE(c2->paneCount(), 1);
        QCOMPARE(c2->panes().first(), p2);
        QVERIFY(p2->backend()->isConnected());
    }

    void testPaneDetachRequestedSignalPopsToNewTab() {
        TabManager tabManager;
        SessionConfig cfg1; cfg1.name = "Alpha"; cfg1.protocol = "Mock";
        SessionConfig cfg2; cfg2.name = "Beta"; cfg2.protocol = "Mock";

        auto c1 = tabManager.createTabWithSession(cfg1);
        auto p2 = c1->createAndAddPane(cfg2);
        QCOMPARE(tabManager.count(), 1);
        QCOMPARE(c1->paneCount(), 2);

        // Emit detach requested (as triggered by context menu)
        emit p2->detachRequested(p2);

        QCOMPARE(tabManager.count(), 2);
        QCOMPARE(c1->paneCount(), 1);
        auto c2 = tabManager.activeContainer();
        QCOMPARE(c2->paneCount(), 1);
        QCOMPARE(c2->panes().first(), p2);
        QVERIFY(p2->backend()->isConnected());
    }
};

QTEST_MAIN(TestTiling)
#include "test_tiling.moc"

