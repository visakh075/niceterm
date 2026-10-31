#include "TabManager.h"
#include "IconHelper.h"
#include "Theme.h"
#include <QToolButton>
#include <QMenu>

namespace NiceTerm {

TabManager::TabManager(QWidget* parent)
    : QTabWidget(parent)
{
    setupUi();
}

void TabManager::setupUi() {
    setTabsClosable(true);
    setMovable(true);
    setDocumentMode(false);

    connect(this, &QTabWidget::tabCloseRequested, this, &TabManager::onTabCloseRequested);
    connect(this, &QTabWidget::currentChanged, this, &TabManager::onCurrentTabChanged);

    // Custom context menu for tab bar
    tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabBar(), &QTabBar::customContextMenuRequested, this, [this](const QPoint& pos) {
        int tabIndex = tabBar()->tabAt(pos);
        if (tabIndex < 0) return;
        QMenu menu(this);
        menu.addAction(IconHelper::closeIcon(), "Close Tab", this, [this, tabIndex]() {
            onTabCloseRequested(tabIndex);
        });
        menu.addAction("Close Other Tabs", this, [this, tabIndex]() {
            auto keepWidget = widget(tabIndex);
            for (int i = count() - 1; i >= 0; --i) {
                if (widget(i) != keepWidget) {
                    onTabCloseRequested(i);
                }
            }
        });
        menu.addSeparator();
        menu.addAction(IconHelper::newTabIcon(), "New Tab", this, [this]() {
            SessionConfig cfg;
            cfg.name = "Terminal";
            cfg.protocol = "Mock";
            createTabWithSession(cfg);
        });
        menu.exec(tabBar()->mapToGlobal(pos));
    });

    // Corner widget for sleek "+" button
    auto newTabBtn = new QToolButton(this);
    newTabBtn->setIcon(IconHelper::plusIcon(QColor(180, 180, 180)));
    newTabBtn->setIconSize(QSize(14, 14));
    newTabBtn->setFixedSize(24, 24);
    newTabBtn->setAutoRaise(true);
    newTabBtn->setToolTip("Open New Tab (Ctrl+T)");
    newTabBtn->setStyleSheet(Theme::newTabButtonStyle());
    connect(newTabBtn, &QToolButton::clicked, this, [this]() {
        SessionConfig cfg;
        cfg.name = "Terminal";
        cfg.protocol = "Mock";
        createTabWithSession(cfg);
    });
    setCornerWidget(newTabBtn, Qt::TopRightCorner);
}

TilingContainer* TabManager::createTab(const QString& title) {
    auto container = new TilingContainer(this);
    int idx = addTab(container, title);
    setCurrentIndex(idx);

    // Dedicated custom close button on tab
    auto closeBtn = new QToolButton(tabBar());
    closeBtn->setObjectName("tabCloseButton");
    closeBtn->setIcon(IconHelper::closeIcon(QColor(170, 170, 170)));
    closeBtn->setIconSize(QSize(10, 10));
    closeBtn->setFixedSize(18, 18);
    closeBtn->setAutoRaise(true);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip("Close Tab (Ctrl+W)");
    closeBtn->setStyleSheet(Theme::tabCloseButtonStyle());
    connect(closeBtn, &QToolButton::clicked, this, [this, container]() {
        int i = indexOf(container);
        if (i >= 0) {
            onTabCloseRequested(i);
        }
    });
    tabBar()->setTabButton(idx, QTabBar::RightSide, closeBtn);

    connect(container, &TilingContainer::empty, this, [this, container]() {
        int i = indexOf(container);
        if (i >= 0) {
            onTabCloseRequested(i);
        }
    });

    connect(container, &TilingContainer::activePaneChanged, this, [this, container](TerminalPane* pane) {
        if (currentWidget() == container) {
            emit activePaneChanged(pane);
        }
    });

    return container;
}

TilingContainer* TabManager::createTabWithSession(const SessionConfig& config) {
    auto container = createTab(config.name);
    auto pane = container->createAndAddPane(config);

    connect(pane, &TerminalPane::titleChanged, this, [this, container](const QString& title) {
        int idx = indexOf(container);
        if (idx >= 0 && !title.isEmpty()) {
            setTabText(idx, title);
        }
    });

    return container;
}

TilingContainer* TabManager::activeContainer() const {
    return qobject_cast<TilingContainer*>(currentWidget());
}

TerminalPane* TabManager::activePane() const {
    auto container = activeContainer();
    return container ? container->activePane() : nullptr;
}

QToolButton* TabManager::tabCloseButton(int index) const {
    if (index < 0 || index >= count()) return nullptr;
    return qobject_cast<QToolButton*>(tabBar()->tabButton(index, QTabBar::RightSide));
}

void TabManager::duplicateActivePane() {
    auto container = activeContainer();
    if (container) {
        container->duplicatePane(nullptr);
    }
}

void TabManager::splitActivePane(Qt::Orientation orientation) {
    auto container = activeContainer();
    if (container) {
        container->splitPane(nullptr, orientation);
    }
}

void TabManager::applyTilingToActiveTab(TilingMethod method) {
    auto container = activeContainer();
    if (container) {
        container->applyTilingMethod(method);
    }
}

void TabManager::onTabCloseRequested(int index) {
    auto widget = this->widget(index);
    removeTab(index);
    if (widget) {
        widget->deleteLater();
    }
}

void TabManager::onCurrentTabChanged(int index) {
    Q_UNUSED(index);
    emit activePaneChanged(activePane());
}

} // namespace NiceTerm

