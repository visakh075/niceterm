#include "TabManager.h"
#include "WelcomeWidget.h"
#include "AppLogWidget.h"
#include "SftpBrowserDialog.h"
#include "NiceTabBar.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/AppConfig.h"
#include "../backend/LocalBackend.h"
#include <QToolButton>
#include <QMenu>
#include <QStyle>
#include <QInputDialog>
#include <QTimer>
#include <QSharedPointer>
#include <QPointer>
#include <QMimeData>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDataStream>

namespace NiceTerm {

TabManager::TabManager(QWidget* parent)
    : QTabWidget(parent)
{
    setTabBar(new NiceTabBar(this));
    setupUi();
}

void TabManager::setupUi() {
    setTabsClosable(true);
    setMovable(true);
    setDocumentMode(false);
    setAcceptDrops(true);

    connect(this, &QTabWidget::tabCloseRequested, this, &TabManager::onTabCloseRequested);
    connect(this, &QTabWidget::currentChanged, this, &TabManager::onCurrentTabChanged);
    connect(tabBar(), &QTabBar::tabMoved, this, [this](int, int) {
        markWorkspaceModified();
    });

    auto tb = qobject_cast<NiceTabBar*>(tabBar());
    if (tb) {
        connect(tb, &NiceTabBar::tabClubRequested, this, [this](int src, int dst) {
            clubTabs(src, dst, DropZone::Center);
        });
        connect(tb, &NiceTabBar::paneDropOnTabRequested, this, &TabManager::onPaneDropOnTabRequested);
        connect(tb, &NiceTabBar::paneDropOnNewTabRequested, this, &TabManager::onPaneDropOnNewTabRequested);
    }

    // Double-click tab to rename
    connect(tabBar(), &QTabBar::tabBarDoubleClicked, this, &TabManager::promptRenameTab);

    // Custom context menu for tab bar
    tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabBar(), &QTabBar::customContextMenuRequested, this, [this](const QPoint& pos) {
        int tabIndex = tabBar()->tabAt(pos);
        if (tabIndex < 0) return;
        QMenu menu(this);
        if (qobject_cast<TilingContainer*>(widget(tabIndex)) || qobject_cast<SftpBrowserWidget*>(widget(tabIndex))) {
            menu.addAction(IconHelper::editIcon(), "Rename Tab...", this, [this, tabIndex]() {
                promptRenameTab(tabIndex);
            });
            if (!widget(tabIndex)->property("customTabTitle").toString().isEmpty()) {
                menu.addAction("Reset Tab Name", this, [this, tabIndex]() {
                    renameTab(tabIndex, QString());
                });
            }
            menu.addSeparator();
        }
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
            cfg.name = "Local Terminal";
            cfg.protocol = "Local";
            cfg.localShell = LocalBackend::defaultShell();
            cfg.workingDirectory = QDir::homePath();
            cfg.fontFamily = AppConfig::instance().font.terminalFontFamily;
            cfg.fontSize = AppConfig::instance().font.terminalFontSize;
            cfg.colorScheme = AppConfig::instance().theme;
            createTabWithSession(cfg);
        });
        menu.exec(tabBar()->mapToGlobal(pos));
    });

    // Corner widget for sleek "+" button
    m_newTabBtn = new QToolButton(this);
    m_newTabBtn->setObjectName("newTabButton");
    m_newTabBtn->setIcon(IconHelper::plusIcon());
    m_newTabBtn->setIconSize(QSize(14, 14));
    m_newTabBtn->setFixedSize(24, 24);
    m_newTabBtn->setAutoRaise(true);
    m_newTabBtn->setToolTip("Open New Tab (Ctrl+T)");
    m_newTabBtn->setStyleSheet(Theme::newTabButtonStyle());
    m_newTabBtn->setAcceptDrops(true);
    m_newTabBtn->installEventFilter(this);
    connect(m_newTabBtn, &QToolButton::clicked, this, [this]() {
        SessionConfig cfg;
        cfg.name = "Local Terminal";
        cfg.protocol = "Local";
        cfg.localShell = LocalBackend::defaultShell();
        cfg.workingDirectory = QDir::homePath();
        cfg.fontFamily = AppConfig::instance().font.terminalFontFamily;
        cfg.fontSize = AppConfig::instance().font.terminalFontSize;
        cfg.colorScheme = AppConfig::instance().theme;
        createTabWithSession(cfg);
    });
    setCornerWidget(m_newTabBtn, Qt::TopRightCorner);
}

WelcomeWidget* TabManager::showWelcomeTab() {
    for (int i = 0; i < count(); ++i) {
        auto w = qobject_cast<WelcomeWidget*>(widget(i));
        if (w) {
            setCurrentIndex(i);
            w->reloadSessions();
            w->reloadWorkspaces();
            return w;
        }
    }

    auto welcome = new WelcomeWidget(this);
    connect(welcome, &WelcomeWidget::connectLocalRequested, this, [this]() {
        SessionConfig cfg;
        cfg.name = "Local Terminal";
        cfg.protocol = "Local";
        cfg.localShell = LocalBackend::defaultShell();
        cfg.workingDirectory = QDir::homePath();
        cfg.fontFamily = AppConfig::instance().font.terminalFontFamily;
        cfg.fontSize = AppConfig::instance().font.terminalFontSize;
        cfg.colorScheme = AppConfig::instance().theme;
        createTabWithSession(cfg);
    });

    connect(welcome, &WelcomeWidget::connectSessionRequested, this, [this](const SessionConfig& config) {
        createTabWithSession(config);
    });

    connect(welcome, &WelcomeWidget::newSessionDialogRequested, this, &TabManager::newSessionDialogRequested);
    connect(welcome, &WelcomeWidget::openSftpRequested, this, &TabManager::openSftpRequested);
    connect(welcome, &WelcomeWidget::importSshConfigRequested, this, &TabManager::importSshConfigRequested);
    connect(welcome, &WelcomeWidget::openWorkspaceRequested, this, &TabManager::openWorkspaceRequested);

    int idx = addTab(welcome, IconHelper::appIcon(), "Welcome");
    setCurrentIndex(idx);

    auto closeBtn = new QToolButton(tabBar());
    closeBtn->setObjectName("tabCloseButton");
    closeBtn->setIcon(IconHelper::closeIcon());
    closeBtn->setIconSize(QSize(10, 10));
    closeBtn->setFixedSize(18, 18);
    closeBtn->setAutoRaise(true);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip("Close Tab (Ctrl+W)");
    closeBtn->setStyleSheet(Theme::tabCloseButtonStyle());
    connect(closeBtn, &QToolButton::clicked, this, [this, welcome]() {
        int i = indexOf(welcome);
        if (i >= 0) {
            onTabCloseRequested(i);
        }
    });
    tabBar()->setTabButton(idx, QTabBar::RightSide, closeBtn);

    return welcome;
}

AppLogWidget* TabManager::showAppLogTab() {
    for (int i = 0; i < count(); ++i) {
        auto w = qobject_cast<AppLogWidget*>(widget(i));
        if (w) {
            setCurrentIndex(i);
            w->reloadLog();
            return w;
        }
    }

    auto logWidget = new AppLogWidget(this);
    int idx = addTab(logWidget, IconHelper::logIcon(), "Application Logs");
    setCurrentIndex(idx);

    auto closeBtn = new QToolButton(tabBar());
    closeBtn->setObjectName("tabCloseButton");
    closeBtn->setIcon(IconHelper::closeIcon());
    closeBtn->setIconSize(QSize(10, 10));
    closeBtn->setFixedSize(18, 18);
    closeBtn->setAutoRaise(true);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip("Close Tab (Ctrl+W)");
    closeBtn->setStyleSheet(Theme::tabCloseButtonStyle());
    connect(closeBtn, &QToolButton::clicked, this, [this, logWidget]() {
        int i = indexOf(logWidget);
        if (i >= 0) {
            onTabCloseRequested(i);
        }
    });
    tabBar()->setTabButton(idx, QTabBar::RightSide, closeBtn);

    return logWidget;
}

bool TabManager::isWelcomeTabActive() const {
    return qobject_cast<WelcomeWidget*>(currentWidget()) != nullptr;
}

WelcomeWidget* TabManager::welcomeWidget() const {
    for (int i = 0; i < count(); ++i) {
        auto w = qobject_cast<WelcomeWidget*>(widget(i));
        if (w) return w;
    }
    return nullptr;
}

SftpBrowserWidget* TabManager::openSftpTab(const SessionConfig& config) {
    QString key = !config.id.isEmpty()
        ? config.id
        : (config.host + ":" + QString::number(config.port > 0 ? config.port : 22));

    for (int i = 0; i < count(); ++i) {
        if (auto container = qobject_cast<TilingContainer*>(widget(i))) {
            for (auto p : container->panes()) {
                if (p && p->isSftpPane() && p->property("sftpKey").toString() == key) {
                    setCurrentIndex(i);
                    container->setActivePane(p);
                    return p->sftpWidget();
                }
            }
        }
    }

    SessionConfig sftpCfg = config;
    sftpCfg.protocol = "SFTP";
    if (sftpCfg.name.isEmpty()) {
        sftpCfg.name = sftpCfg.host;
    }

    auto container = createTabWithSession(sftpCfg);
    if (container && !container->panes().isEmpty()) {
        auto pane = container->panes().first();
        pane->setProperty("sftpKey", key);
        int idx = indexOf(container);
        if (idx >= 0) {
            setTabIcon(idx, IconHelper::sftpIcon());
            setTabText(idx, QString("SFTP: %1").arg(sftpCfg.name));
        }
        return pane->sftpWidget();
    }
    return nullptr;
}

TilingContainer* TabManager::createTab(const QString& title) {
    auto container = new TilingContainer(this);
    int idx = addTab(container, title);
    setCurrentIndex(idx);
    markWorkspaceModified();

    // Dedicated custom close button on tab
    auto closeBtn = new QToolButton(tabBar());
    closeBtn->setObjectName("tabCloseButton");
    closeBtn->setIcon(IconHelper::closeIcon());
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
        int i = indexOf(container);
        if (i >= 0) {
            updateTabHeader(i);
        }
    });

    connect(container, &TilingContainer::paneCountChanged, this, [this, container](int count) {
        Q_UNUSED(count);
        int i = indexOf(container);
        if (i >= 0) {
            updateTabHeader(i);
        }
        markWorkspaceModified();
    });

    connect(container, &TilingContainer::detachPaneRequested, this, [this](TerminalPane* pane) {
        detachPaneToNewTab(pane);
    });

    connect(container, &TilingContainer::tabLoggingStateChanged, this, [this, container](bool) {
        int idx = indexOf(container);
        if (idx >= 0) {
            updateTabHeader(idx);
        }
        emit loggingStateChanged();
    });

    connect(container, &TilingContainer::paneLoggingChanged, this, [this]() {
        emit loggingStateChanged();
    });

    connect(container, &TilingContainer::textCopied, this, &TabManager::textCopied);

    return container;
}

TilingContainer* TabManager::createTabWithSession(const SessionConfig& config) {
    auto container = createTab(config.name);
    auto pane = container->createAndAddPane(config);

    connect(pane, &TerminalPane::titleChanged, this, [this, container]() {
        int idx = indexOf(container);
        if (idx >= 0) {
            updateTabHeader(idx);
        }
    });

    int idx = indexOf(container);
    if (idx >= 0) {
        updateTabHeader(idx);
    }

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

void TabManager::clubTabs(int sourceTabIndex, int targetTabIndex, DropZone zone) {
    if (sourceTabIndex < 0 || sourceTabIndex >= count() ||
        targetTabIndex < 0 || targetTabIndex >= count() ||
        sourceTabIndex == targetTabIndex) {
        return;
    }

    auto srcContainer = qobject_cast<TilingContainer*>(widget(sourceTabIndex));
    auto dstContainer = qobject_cast<TilingContainer*>(widget(targetTabIndex));
    if (!srcContainer || !dstContainer) return;

    QList<TerminalPane*> panesToMove = srcContainer->panes();
    for (auto p : panesToMove) {
        srcContainer->detachPane(p);
        dstContainer->insertPaneAt(p, (zone == DropZone::Left || zone == DropZone::Top) ? 0 : dstContainer->panes().size(), zone);
        connect(p, &TerminalPane::titleChanged, this, [this, dstContainer]() {
            int i = indexOf(dstContainer);
            if (i >= 0) {
                updateTabHeader(i);
            }
        });
    }

    updateTabHeader(indexOf(dstContainer));
    setCurrentIndex(indexOf(dstContainer));
}

TilingContainer* TabManager::detachPaneToNewTab(TerminalPane* pane, int targetIndex) {
    if (!pane) return nullptr;

    TilingContainer* srcContainer = nullptr;
    QObject* p = pane->parent();
    while (p) {
        srcContainer = qobject_cast<TilingContainer*>(p);
        if (srcContainer) break;
        p = p->parent();
    }

    if (srcContainer) {
        if (srcContainer->paneCount() <= 1) {
            return srcContainer;
        }
        srcContainer->detachPane(pane);
    }

    auto newContainer = createTab(pane->config().name);
    newContainer->addPane(pane);

    connect(pane, &TerminalPane::titleChanged, this, [this, newContainer]() {
        int i = indexOf(newContainer);
        if (i >= 0) {
            updateTabHeader(i);
        }
    });

    int newIdx = indexOf(newContainer);
    if (targetIndex >= 0 && targetIndex < count() && targetIndex != newIdx) {
        tabBar()->moveTab(newIdx, targetIndex);
        newIdx = targetIndex;
    }

    updateTabHeader(newIdx);
    setCurrentIndex(newIdx);
    return newContainer;
}

void TabManager::renameTab(int index, const QString& newTitle) {
    if (index < 0 || index >= count()) return;
    QWidget* w = widget(index);
    if (!w) return;

    QString trimmed = newTitle.trimmed();
    w->setProperty("customTabTitle", trimmed);

    if (qobject_cast<TilingContainer*>(w)) {
        updateTabHeader(index);
    } else if (auto sftp = qobject_cast<SftpBrowserWidget*>(w)) {
        if (!trimmed.isEmpty()) {
            setTabText(index, trimmed);
        } else {
            setTabText(index, QString("SFTP: %1").arg(sftp->config().name));
        }
    }
    markWorkspaceModified();
}

void TabManager::promptRenameTab(int index) {
    if (index < 0 || index >= count()) return;
    QWidget* w = widget(index);
    if (!qobject_cast<TilingContainer*>(w) && !qobject_cast<SftpBrowserWidget*>(w)) return;

    QString current = w->property("customTabTitle").toString();
    if (current.isEmpty()) {
        current = tabText(index);
        if (current.startsWith("● ")) {
            current = current.mid(2);
        }
    }

    bool ok = false;
    QString newTitle = QInputDialog::getText(
        this,
        "Rename Tab",
        "Tab name (leave empty to reset):",
        QLineEdit::Normal,
        current,
        &ok);
    if (ok) {
        renameTab(index, newTitle);
    }
}

void TabManager::updateTabHeader(int index) {
    if (index < 0 || index >= count()) return;
    auto container = qobject_cast<TilingContainer*>(widget(index));
    if (!container || container->panes().isEmpty()) return;

    const auto& panes = container->panes();
    QString customTitle = container->property("customTabTitle").toString().trimmed();
    QString title;
    if (panes.size() == 1) {
        auto pane = panes.first();
        title = customTitle.isEmpty() ? pane->config().name : customTitle;
        QString proto = pane->config().protocol.trimmed().toUpper();
        QIcon tabIcon = (proto == "SSH") ? IconHelper::sshIcon() :
                        (proto == "SERIAL") ? IconHelper::serialIcon() :
                        IconHelper::mockIcon();
        setTabIcon(index, tabIcon);
    } else {
        auto active = container->activePane() ? container->activePane() : panes.first();
        title = customTitle.isEmpty()
            ? QString("%1 (+%2)").arg(active->config().name).arg(panes.size() - 1)
            : customTitle;
        setTabIcon(index, IconHelper::splitVerticalIcon());
    }

    if (container->isTabLoggingActive()) {
        title = "● " + title;
    }
    setTabText(index, title);
}

bool TabManager::isCurrentTabLoggingActive() const {
    auto c = activeContainer();
    return c ? c->isTabLoggingActive() : false;
}

void TabManager::toggleCurrentTabLogging() {
    auto c = activeContainer();
    if (!c) return;
    if (c->isTabLoggingActive()) {
        c->stopTabLogging();
    } else {
        c->startTabLogging();
    }
}

void TabManager::startCurrentTabLogging(const QString& baseFolder) {
    auto c = activeContainer();
    if (c) {
        c->startTabLogging(baseFolder);
    }
}

void TabManager::stopCurrentTabLogging() {
    auto c = activeContainer();
    if (c) {
        c->stopTabLogging();
    }
}

void TabManager::onPaneDropOnTabRequested(TerminalPane* pane, int targetTabIndex) {
    if (!pane || targetTabIndex < 0 || targetTabIndex >= count()) return;
    auto dstContainer = qobject_cast<TilingContainer*>(widget(targetTabIndex));
    if (!dstContainer) return;

    TilingContainer* srcContainer = nullptr;
    QObject* p = pane->parent();
    while (p) {
        srcContainer = qobject_cast<TilingContainer*>(p);
        if (srcContainer) break;
        p = p->parent();
    }

    if (srcContainer == dstContainer) return;

    if (srcContainer) {
        srcContainer->detachPane(pane);
    }
    dstContainer->addPane(pane);

    connect(pane, &TerminalPane::titleChanged, this, [this, dstContainer]() {
        int i = indexOf(dstContainer);
        if (i >= 0) {
            updateTabHeader(i);
        }
    });

    updateTabHeader(targetTabIndex);
    setCurrentIndex(targetTabIndex);
}

void TabManager::onPaneDropOnNewTabRequested(TerminalPane* pane) {
    detachPaneToNewTab(pane);
}

void TabManager::applyTheme() {
    if (m_newTabBtn) {
        m_newTabBtn->setIcon(IconHelper::plusIcon());
        m_newTabBtn->setStyleSheet(Theme::newTabButtonStyle());
    }
    for (int i = 0; i < count(); ++i) {
        auto btn = qobject_cast<QToolButton*>(tabBar()->tabButton(i, QTabBar::RightSide));
        if (btn) {
            btn->setIcon(IconHelper::closeIcon());
            btn->setStyleSheet(Theme::tabCloseButtonStyle());
        }
        auto container = qobject_cast<TilingContainer*>(widget(i));
        if (container) {
            container->applyTheme();
            updateTabHeader(i);
        }
        auto welcome = qobject_cast<WelcomeWidget*>(widget(i));
        if (welcome) {
            welcome->applyTheme();
        }
        auto sftp = qobject_cast<SftpBrowserWidget*>(widget(i));
        if (sftp) {
            sftp->applyTheme();
            setTabIcon(i, IconHelper::sftpIcon());
        }
        auto logWidget = qobject_cast<AppLogWidget*>(widget(i));
        if (logWidget) {
            logWidget->applyTheme();
            setTabIcon(i, IconHelper::logIcon());
        }
    }
    tabBar()->style()->unpolish(tabBar());
    tabBar()->style()->polish(tabBar());
    style()->unpolish(this);
    style()->polish(this);
}

void TabManager::onTabCloseRequested(int index) {
    auto widget = this->widget(index);
    removeTab(index);
    if (widget) {
        widget->deleteLater();
    }
    if (count() == 0) {
        showWelcomeTab();
    }
    markWorkspaceModified();
}

void TabManager::onCurrentTabChanged(int index) {
    Q_UNUSED(index);
    auto pane = activePane();
    if (pane && pane->terminalWidget()) {
        pane->terminalWidget()->setFocus();
    }
    emit activePaneChanged(pane);
    emit loggingStateChanged();
}

void TabManager::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-pane") ||
        event->mimeData()->hasFormat("application/x-niceterm-tab")) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void TabManager::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-pane") ||
        event->mimeData()->hasFormat("application/x-niceterm-tab")) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void TabManager::dropEvent(QDropEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-pane");
        QDataStream ds(data);
        quintptr ptrVal = 0;
        ds >> ptrVal;
        auto pane = reinterpret_cast<TerminalPane*>(ptrVal);
        if (pane) {
            detachPaneToNewTab(pane);
            event->acceptProposedAction();
            return;
        }
    } else if (event->mimeData()->hasFormat("application/x-niceterm-tab")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-tab");
        QDataStream ds(data);
        int srcTabIndex = -1;
        quintptr ptrVal = 0;
        ds >> srcTabIndex >> ptrVal;
        if (srcTabIndex >= 0 && srcTabIndex < count()) {
            tabBar()->moveTab(srcTabIndex, count() - 1);
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

bool TabManager::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_newTabBtn) {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
            auto de = static_cast<QDropEvent*>(event);
            if (de->mimeData()->hasFormat("application/x-niceterm-pane") ||
                de->mimeData()->hasFormat("application/x-niceterm-tab")) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto de = static_cast<QDropEvent*>(event);
            dropEvent(de);
            return true;
        }
    }
    return QTabWidget::eventFilter(watched, event);
}

WorkspaceConfig TabManager::exportWorkspace(const QString& name) const {
    WorkspaceConfig ws;
    if (!name.isEmpty()) {
        ws.name = name;
    }
    ws.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    int currentContainerIdx = 0;
    for (int i = 0; i < count(); ++i) {
        auto container = qobject_cast<TilingContainer*>(widget(i));
        if (!container || container->paneCount() == 0) {
            continue;
        }
        if (i == currentIndex()) {
            ws.activeTabIndex = currentContainerIdx;
        }
        WorkspaceTab tab;
        QString rawTitle = tabText(i);
        if (rawTitle.startsWith("● ")) {
            rawTitle = rawTitle.mid(2);
        }
        tab.title = rawTitle;
        tab.customTitle = container->property("customTabTitle").toString().trimmed();
        tab.tilingMethod = static_cast<int>(container->currentTilingMethod());
        tab.root = container->exportLayout();
        ws.tabs.append(tab);
        ++currentContainerIdx;
    }
    return ws;
}

void TabManager::markWorkspaceModified() {
    if (!m_restoringWorkspace) {
        emit workspaceModified();
    }
}

void TabManager::restoreWorkspace(const WorkspaceConfig& workspace) {
    m_restoringWorkspace = true;
    qInfo().noquote() << QString("[Workspace] Restoring '%1' (%2 tab(s), %3 pane(s))")
                             .arg(workspace.name)
                             .arg(workspace.tabs.size())
                             .arg(workspace.totalPaneCount());
    // Close all existing tabs cleanly
    bool prevBlocked = signalsBlocked();
    blockSignals(true);
    while (count() > 0) {
        QWidget* w = widget(0);
        removeTab(0);
        if (w) {
            w->deleteLater();
        }
    }
    blockSignals(prevBlocked);

    if (workspace.tabs.isEmpty()) {
        showWelcomeTab();
        return;
    }

    QList<TerminalPane*> sshPanes;
    QList<TerminalPane*> sftpPanes;

    for (const auto& tab : workspace.tabs) {
        auto container = createTab(tab.title);
        if (!tab.customTitle.isEmpty()) {
            container->setProperty("customTabTitle", tab.customTitle);
        }
        container->restoreLayout(tab.root, true);
        int idx = indexOf(container);
        if (idx >= 0) {
            updateTabHeader(idx);
            if (!tab.customTitle.isEmpty()) {
                setTabText(idx, container->isTabLoggingActive() ? ("● " + tab.customTitle) : tab.customTitle);
            } else if (!tab.title.isEmpty()) {
                setTabText(idx, tab.title);
            }
            if (container->paneCount() == 1 && container->panes().first()->isSftpPane()) {
                setTabIcon(idx, IconHelper::sftpIcon());
            }
        }
        for (TerminalPane* p : container->panes()) {
            if (!p) continue;
            if (p->isSftpPane()) {
                sftpPanes.append(p);
            } else if (p->config().protocol.compare("SSH", Qt::CaseInsensitive) == 0) {
                sshPanes.append(p);
            }
        }
    }

    // Stagger SSH panes that use ProxyJump through another SSH pane in the workspace
    // so the jump host's ControlMaster mux socket authenticates (including 2FA) once first.
    for (TerminalPane* sshPane : sshPanes) {
        if (!sshPane->property("deferredSshConnect").toBool()) continue;

        const QStringList hops = sshPane->config().proxyJump.split(',', Qt::SkipEmptyParts);
        TerminalPane* jumpPane = nullptr;
        for (const QString& rawHop : hops) {
            QString hop = rawHop.trimmed();
            if (hop.isEmpty()) continue;
            for (TerminalPane* candidate : sshPanes) {
                if (candidate == sshPane) continue;
                const SessionConfig cCfg = candidate->config();
                QString userHost = cCfg.username.isEmpty() ? cCfg.host : (cCfg.username + "@" + cCfg.host);
                if (cCfg.name.compare(hop, Qt::CaseInsensitive) == 0 ||
                    cCfg.host.compare(hop, Qt::CaseInsensitive) == 0 ||
                    userHost.compare(hop, Qt::CaseInsensitive) == 0) {
                    jumpPane = candidate;
                    break;
                }
            }
            if (jumpPane) break;
        }

        if (jumpPane) {
            QPointer<TerminalPane> sshPtr(sshPane);
            auto triggered = QSharedPointer<bool>::create(false);
            auto launchSsh = [sshPtr, triggered]() {
                if (*triggered || !sshPtr) return;
                *triggered = true;
                sshPtr->connectSession();
            };
            connect(jumpPane, &TerminalPane::firstOutputReceived, sshPane, [sshPtr, launchSsh]() {
                if (!sshPtr) return;
                QTimer::singleShot(350, sshPtr.data(), launchSsh);
            });
            QTimer::singleShot(15000, sshPane, launchSsh);
        } else {
            sshPane->connectSession();
        }
    }

    // Stagger SFTP panes that share a host with an SSH pane in the workspace so the
    // SSH ControlMaster mux socket authenticates (including 2FA/TOTP) once first.
    for (TerminalPane* sftpPane : sftpPanes) {
        auto sftpWidget = sftpPane->sftpWidget();
        if (!sftpWidget) continue;
        QString targetDir = sftpPane->property("deferredSftpDir").toString();
        if (targetDir.isEmpty()) targetDir = ".";

        const SessionConfig sftpCfg = sftpPane->config();
        TerminalPane* matchingSsh = nullptr;
        for (TerminalPane* sshPane : sshPanes) {
            const SessionConfig sshCfg = sshPane->config();
            if (sshCfg.host.compare(sftpCfg.host, Qt::CaseInsensitive) == 0 &&
                (sshCfg.username.isEmpty() || sftpCfg.username.isEmpty() ||
                 sshCfg.username == sftpCfg.username)) {
                matchingSsh = sshPane;
                break;
            }
        }

        if (matchingSsh) {
            QPointer<SftpBrowserWidget> sftpPtr(sftpWidget);
            auto triggered = QSharedPointer<bool>::create(false);
            auto launchSftp = [sftpPtr, triggered, targetDir]() {
                if (*triggered || !sftpPtr) return;
                *triggered = true;
                sftpPtr->navigateTo(targetDir);
            };
            connect(matchingSsh, &TerminalPane::firstOutputReceived, sftpWidget, [sftpPtr, launchSftp]() {
                if (!sftpPtr) return;
                QTimer::singleShot(350, sftpPtr.data(), launchSftp);
            });
            QTimer::singleShot(15000, sftpWidget, launchSftp);
        } else {
            QPointer<SftpBrowserWidget> sftpPtr(sftpWidget);
            QTimer::singleShot(100, sftpWidget, [sftpPtr, targetDir]() {
                if (sftpPtr) sftpPtr->navigateTo(targetDir);
            });
        }
    }

    int targetTab = qBound(0, workspace.activeTabIndex, count() - 1);
    setCurrentIndex(targetTab);
    onCurrentTabChanged(targetTab);
    m_restoringWorkspace = false;
}

} // namespace NiceTerm
