#include "MainWindow.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../core/ConfigManager.h"
#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QMessageBox>
#include <QFileDialog>
#include <QApplication>
#include <QAction>
#include <QKeySequence>
#include <QFileInfo>
#include <QMenu>

namespace NiceTerm {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle("NiceTerm");
    resize(1200, 750);
    setStyleSheet(Theme::getDarkStyleSheet());

    setupUi();

    ConfigManager::instance().load();
    auto sessions = ConfigManager::instance().sessions();
    if (!sessions.isEmpty()) {
        m_tabManager->createTabWithSession(sessions.first());
    } else {
        SessionConfig defaultCfg;
        defaultCfg.name = "Local Terminal";
        defaultCfg.protocol = "Mock";
        m_tabManager->createTabWithSession(defaultCfg);
    }
}

void MainWindow::setupUi() {
    setupMenuBar();
    setupToolBar();
    setupStatusBar();

    // Central Tab Manager
    m_tabManager = new TabManager(this);
    setCentralWidget(m_tabManager);
    connect(m_tabManager, &TabManager::activePaneChanged, this, &MainWindow::onActivePaneChanged);

    // Left Navigator Dock
    m_navigatorDock = new QDockWidget("SESSIONS", this);
    m_navigatorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_navigatorDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

    m_navigator = new SessionNavigator(m_navigatorDock);
    connect(m_navigator, &SessionNavigator::sessionConnectRequested, this, &MainWindow::onSessionConnectRequested);
    m_navigatorDock->setWidget(m_navigator);

    addDockWidget(Qt::LeftDockWidgetArea, m_navigatorDock);
}

void MainWindow::setupMenuBar() {
    auto menuBar = this->menuBar();

    // File Menu
    auto fileMenu = menuBar->addMenu("&File");
    fileMenu->addAction(IconHelper::newTabIcon(), "New &Tab", this, &MainWindow::onNewTabTriggered, QKeySequence::AddTab);
    fileMenu->addAction(IconHelper::closeIcon(), "&Close Pane / Tab", this, [this]() {
        auto pane = m_tabManager->activePane();
        auto container = m_tabManager->activeContainer();
        if (container && pane) {
            container->removePane(pane);
        }
    }, QKeySequence::Close);
    fileMenu->addSeparator();
    fileMenu->addAction(IconHelper::sshIcon(), "&Import OpenSSH Config...", m_navigator, &SessionNavigator::onImportSshConfigTriggered, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    fileMenu->addSeparator();
    fileMenu->addAction("E&xit", this, &QWidget::close, QKeySequence::Quit);

    // Edit Menu
    auto editMenu = menuBar->addMenu("&Edit");
    editMenu->addAction("&Copy", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->terminalWidget()->copySelectionToClipboard();
    }, QKeySequence::Copy);
    editMenu->addAction("&Paste", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->terminalWidget()->pasteFromClipboard();
    }, QKeySequence::Paste);
    editMenu->addAction("Select &All", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->terminalWidget()->selectAll();
    }, QKeySequence::SelectAll);
    editMenu->addAction("Clear &Buffer", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->terminalWidget()->clearScreen();
    });

    // View Menu
    auto viewMenu = menuBar->addMenu("&View");
    viewMenu->addAction(IconHelper::sidebarIcon(), "Toggle &Navigator Sidebar", this, [this]() {
        m_navigatorDock->setVisible(!m_navigatorDock->isVisible());
    }, QKeySequence(Qt::CTRL | Qt::Key_B));

    // Theme Submenu under View
    auto themeMenu = viewMenu->addMenu("&Theme");
    auto addThemeAction = [this, themeMenu](const QString& title, ThemePreset preset) {
        themeMenu->addAction(title, this, [this, preset]() {
            applyThemePreset(preset);
        });
    };
    addThemeAction("NiceTerm Dark (Default)", ThemePreset::NiceTermDark);
    addThemeAction("Arc Dark", ThemePreset::ArcDark);
    addThemeAction("Arc Light", ThemePreset::ArcLight);
    addThemeAction("Nord Dark", ThemePreset::NordDark);
    addThemeAction("Nord Light", ThemePreset::NordLight);
    themeMenu->addSeparator();
    themeMenu->addAction("Load Custom Theme JSON...", this, [this]() {
        QString file = QFileDialog::getOpenFileName(this, "Select Theme JSON", QString(), "JSON Files (*.json)");
        if (!file.isEmpty()) {
            if (Theme::loadTheme(file)) {
                applyCurrentTheme();
            }
        }
    });

    // Tiling Menu
    auto tilingMenu = menuBar->addMenu("&Tiling");
    tilingMenu->addAction(IconHelper::duplicateIcon(), "&Duplicate Current Pane", this, &MainWindow::onDuplicatePaneTriggered, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    tilingMenu->addAction(IconHelper::splitVerticalIcon(), "Split &Vertically (Side-by-Side)", this, &MainWindow::onSplitVerticalTriggered, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));
    tilingMenu->addAction(IconHelper::splitHorizontalIcon(), "Split &Horizontally (Top/Bottom)", this, &MainWindow::onSplitHorizontalTriggered, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    tilingMenu->addSeparator();
    tilingMenu->addAction(IconHelper::singlePaneIcon(), "Single Pane", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Single); });
    tilingMenu->addAction(IconHelper::splitVerticalIcon(), "2 Panes (Vertical Split)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::SplitVertical); });
    tilingMenu->addAction(IconHelper::splitHorizontalIcon(), "2 Panes (Horizontal Split)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::SplitHorizontal); });
    tilingMenu->addAction(IconHelper::grid2x2Icon(), "4 Panes (2x2 Grid)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Grid2x2); });
    tilingMenu->addAction(IconHelper::onePlusTwoIcon(), "3 Panes (1+2 Layout)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::OnePlusTwo); });
    tilingMenu->addAction(IconHelper::layoutIcon(), "Free Tiling (Custom Splits)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Custom); });

    // Session Menu
    auto sessionMenu = menuBar->addMenu("&Session");
    sessionMenu->addAction(IconHelper::logIcon(), "&Start / Stop Logging...", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->toggleLogging();
    });
    sessionMenu->addAction("&Disconnect", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->disconnectSession();
    });
    sessionMenu->addAction(IconHelper::refreshIcon(), "&Reconnect", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->connectSession();
    });

    // Help Menu
    auto helpMenu = menuBar->addMenu("&Help");
    helpMenu->addAction("&About NiceTerm...", this, &MainWindow::onAboutTriggered);
}

void MainWindow::setupToolBar() {
    auto toolBar = addToolBar("Main Toolbar");
    toolBar->setMovable(false);
    toolBar->setIconSize(QSize(18, 18));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // New Tab
    m_newTabAct = toolBar->addAction(IconHelper::newTabIcon(), "New Tab (Ctrl+T)", this, &MainWindow::onNewTabTriggered);
    m_newTabAct->setToolTip("Open New Tab (Ctrl+T)");

    toolBar->addSeparator();

    // Duplicate Pane
    m_dupAct = toolBar->addAction(IconHelper::duplicateIcon(), "Duplicate Current Pane (Ctrl+Shift+D)", this, &MainWindow::onDuplicatePaneTriggered);
    m_dupAct->setToolTip("Duplicate Active Pane (Ctrl+Shift+D)");

    // Split Vertical
    m_splitVAct = toolBar->addAction(IconHelper::splitVerticalIcon(), "Split Vertically (Ctrl+Shift+E)", this, &MainWindow::onSplitVerticalTriggered);
    m_splitVAct->setToolTip("Split Vertically Side-by-Side (Ctrl+Shift+E)");

    // Split Horizontal
    m_splitHAct = toolBar->addAction(IconHelper::splitHorizontalIcon(), "Split Horizontally (Ctrl+Shift+O)", this, &MainWindow::onSplitHorizontalTriggered);
    m_splitHAct->setToolTip("Split Horizontally Top/Bottom (Ctrl+Shift+O)");

    // Tiling Layout Picker Button with Menu
    m_layoutBtn = new QToolButton(toolBar);
    m_layoutBtn->setIcon(IconHelper::layoutIcon());
    m_layoutBtn->setIconSize(QSize(18, 18));
    m_layoutBtn->setToolTip("Choose Tiling Layout");
    m_layoutBtn->setPopupMode(QToolButton::InstantPopup);
    m_layoutBtn->setAutoRaise(true);

    auto layoutMenu = new QMenu(m_layoutBtn);
    m_singlePaneAct = layoutMenu->addAction(IconHelper::singlePaneIcon(), "Single Pane", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::Single);
    });
    m_splitVLayoutAct = layoutMenu->addAction(IconHelper::splitVerticalIcon(), "Split Vertical", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::SplitVertical);
    });
    m_splitHLayoutAct = layoutMenu->addAction(IconHelper::splitHorizontalIcon(), "Split Horizontal", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::SplitHorizontal);
    });
    m_grid2x2Act = layoutMenu->addAction(IconHelper::grid2x2Icon(), "2x2 Grid", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::Grid2x2);
    });
    m_onePlusTwoAct = layoutMenu->addAction(IconHelper::onePlusTwoIcon(), "1+2 Layout", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::OnePlusTwo);
    });
    m_freeTilingAct = layoutMenu->addAction(IconHelper::layoutIcon(), "Free Tiling", this, [this]() {
        m_tabManager->applyTilingToActiveTab(TilingMethod::Custom);
    });
    m_layoutBtn->setMenu(layoutMenu);
    toolBar->addWidget(m_layoutBtn);

    toolBar->addSeparator();

    // Session Log Toggle
    m_logAct = toolBar->addAction(IconHelper::logIcon(), "Session Logging", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->toggleLogging();
    });
    m_logAct->setToolTip("Start / Stop Session Logging");

    // Toggle Navigator
    m_navAct = toolBar->addAction(IconHelper::sidebarIcon(), "Toggle Navigator (Ctrl+B)", this, [this]() {
        m_navigatorDock->setVisible(!m_navigatorDock->isVisible());
    });
    m_navAct->setToolTip("Toggle Session Navigator (Ctrl+B)");
}

void MainWindow::setupStatusBar() {
    auto sb = statusBar();

    m_statusDot = new QLabel(sb);
    m_statusDot->setFixedSize(8, 8);
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connected));
    sb->addWidget(m_statusDot);

    m_statusSessionLabel = new QLabel("Ready", sb);
    m_statusSessionLabel->setStyleSheet(Theme::statusBarLabelStyle());
    sb->addWidget(m_statusSessionLabel, 1);

    m_statusDimensionsLabel = new QLabel("80 × 24", sb);
    m_statusDimensionsLabel->setStyleSheet(Theme::statusBarMutedStyle());
    sb->addPermanentWidget(m_statusDimensionsLabel);

    m_statusLoggingLabel = new QLabel("Log: Off", sb);
    m_statusLoggingLabel->setStyleSheet(Theme::statusBarMutedStyle());
    sb->addPermanentWidget(m_statusLoggingLabel);
}

void MainWindow::onNewTabTriggered() {
    SessionConfig cfg;
    cfg.name = "Terminal";
    cfg.protocol = "Mock";
    m_tabManager->createTabWithSession(cfg);
}

void MainWindow::onDuplicatePaneTriggered() {
    m_tabManager->duplicateActivePane();
}

void MainWindow::onSplitVerticalTriggered() {
    m_tabManager->splitActivePane(Qt::Horizontal);
}

void MainWindow::onSplitHorizontalTriggered() {
    m_tabManager->splitActivePane(Qt::Vertical);
}

void MainWindow::onSessionConnectRequested(const SessionConfig& config, ConnectMode mode) {
    if (mode == ConnectMode::NewTab || m_tabManager->count() == 0) {
        m_tabManager->createTabWithSession(config);
    } else if (mode == ConnectMode::SplitVertical) {
        auto container = m_tabManager->activeContainer();
        if (container) {
            auto pane = container->createAndAddPane(config);
            container->applyTilingMethod(TilingMethod::SplitVertical);
        } else {
            m_tabManager->createTabWithSession(config);
        }
    } else if (mode == ConnectMode::SplitHorizontal) {
        auto container = m_tabManager->activeContainer();
        if (container) {
            auto pane = container->createAndAddPane(config);
            container->applyTilingMethod(TilingMethod::SplitHorizontal);
        } else {
            m_tabManager->createTabWithSession(config);
        }
    } else { // Default
        auto container = m_tabManager->activeContainer();
        if (container && container->paneCount() == 0) {
            container->createAndAddPane(config);
        } else {
            m_tabManager->createTabWithSession(config);
        }
    }
}

void MainWindow::onActivePaneChanged(TerminalPane* pane) {
    if (!pane) {
        m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Idle));
        m_statusSessionLabel->setText("No active session");
        m_statusDimensionsLabel->setText("-");
        m_statusLoggingLabel->setText("Log: Off");
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(false));
        return;
    }

    SessionConfig cfg = pane->config();
    bool connected = pane->backend()->isConnected();
    m_statusDot->setStyleSheet(Theme::statusDotStyle(connected ? StatusState::Connected : StatusState::Disconnected));

    m_statusSessionLabel->setText(QString("%1 — %2:%3 (%4)").arg(cfg.name, cfg.host).arg(cfg.port).arg(cfg.protocol));
    m_statusDimensionsLabel->setText(QString("%1 × %2").arg(pane->terminalWidget()->terminalCols()).arg(pane->terminalWidget()->terminalRows()));

    if (pane->logger()->isLogging()) {
        m_statusLoggingLabel->setText(QString("● REC (%1 KB)")
            .arg(pane->logger()->bytesWritten() / 1024));
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(true));
    } else {
        m_statusLoggingLabel->setText("Log: Off");
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(false));
    }
}

void MainWindow::applyThemePreset(ThemePreset preset) {
    Theme::applyPreset(preset);
    applyCurrentTheme();
}

void MainWindow::applyCurrentTheme() {
    if (qApp) {
        qApp->setFont(Theme::defaultGuiFont());
    }
    QString qss = Theme::getDarkStyleSheet();
    setStyleSheet(qss);
    if (qApp) {
        qApp->setStyleSheet(qss);
    }
    if (m_statusDot) {
        m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Idle));
    }
    if (m_statusSessionLabel) {
        m_statusSessionLabel->setStyleSheet(Theme::statusBarLabelStyle());
    }
    if (m_statusDimensionsLabel) {
        m_statusDimensionsLabel->setStyleSheet(Theme::statusBarMutedStyle());
    }
    if (m_statusLoggingLabel) {
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarMutedStyle());
    }
    if (m_navigator) {
        m_navigator->applyTheme();
    }
    if (m_tabManager) {
        m_tabManager->applyTheme();
    }
    if (m_newTabAct) m_newTabAct->setIcon(IconHelper::newTabIcon());
    if (m_dupAct) m_dupAct->setIcon(IconHelper::duplicateIcon());
    if (m_splitVAct) m_splitVAct->setIcon(IconHelper::splitVerticalIcon());
    if (m_splitHAct) m_splitHAct->setIcon(IconHelper::splitHorizontalIcon());
    if (m_layoutBtn) m_layoutBtn->setIcon(IconHelper::layoutIcon());
    if (m_singlePaneAct) m_singlePaneAct->setIcon(IconHelper::singlePaneIcon());
    if (m_splitVLayoutAct) m_splitVLayoutAct->setIcon(IconHelper::splitVerticalIcon());
    if (m_splitHLayoutAct) m_splitHLayoutAct->setIcon(IconHelper::splitHorizontalIcon());
    if (m_grid2x2Act) m_grid2x2Act->setIcon(IconHelper::grid2x2Icon());
    if (m_onePlusTwoAct) m_onePlusTwoAct->setIcon(IconHelper::onePlusTwoIcon());
    if (m_freeTilingAct) m_freeTilingAct->setIcon(IconHelper::layoutIcon());
    if (m_logAct) m_logAct->setIcon(IconHelper::logIcon());
    if (m_navAct) m_navAct->setIcon(IconHelper::sidebarIcon());
    if (m_tabManager && m_tabManager->activePane()) {
        onActivePaneChanged(m_tabManager->activePane());
    }
}

void MainWindow::onAboutTriggered() {
    QMessageBox::about(this, "About NiceTerm",
        "<h3>NiceTerm</h3>"
        "<p>Modern Cross-Platform C++ Tera Term Alternative</p>"
        "<ul>"
        "<li><b>Tiling:</b> Tabs consolidate Panes with Single, Vertical, Horizontal, Grid, and 1+2 layouts.</li>"
        "<li><b>Duplication:</b> Instant duplicate pane with identical session settings.</li>"
        "<li><b>Navigator:</b> Hierarchical folders and session configurations with search filter.</li>"
        "<li><b>Logging:</b> Tera Term-style logging (Plain, Raw, Timestamped).</li>"
        "<li><b>Engine:</b> High-DPI double-buffered VT100 / xterm-256color terminal engine.</li>"
        "</ul>");
}

} // namespace NiceTerm
