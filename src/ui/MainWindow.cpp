#include "MainWindow.h"
#include "Theme.h"
#include "ThemeSettingsDialog.h"
#include "IconHelper.h"
#include "LoggingConfigDialog.h"
#include "SessionUnlockDialog.h"
#include "SessionSetupDialog.h"
#include "SftpBrowserDialog.h"
#include "SshConfigImportDialog.h"
#include "WelcomeWidget.h"
#include "KeyVaultDialog.h"
#include "../core/ConfigManager.h"
#include "../core/AppConfig.h"
#include "../backend/LocalBackend.h"
#include "Version.h"
#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QMessageBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QApplication>
#include <QAction>
#include <QKeySequence>
#include <QFileInfo>
#include <QMenu>
#include <QToolTip>
#include <QCheckBox>
#include <QInputDialog>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>

namespace NiceTerm {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle("NiceTerm");
    resize(1200, 750);

    installEventFilter(this);

    setupUi();

    initSessionConfig();

    m_tabManager->showWelcomeTab();
}

void MainWindow::setupUi() {
    // Central Tab Manager
    m_tabManager = new TabManager(this);
    setCentralWidget(m_tabManager);
    connect(m_tabManager, &TabManager::activePaneChanged, this, &MainWindow::onActivePaneChanged);
    connect(m_tabManager, &TabManager::loggingStateChanged, this, &MainWindow::updateLoggingUiState);
    connect(m_tabManager, &TabManager::textCopied, this, [this](const QString& summary) {
        statusBar()->showMessage(summary, 3500);
    });
    connect(m_tabManager, &TabManager::newSessionDialogRequested, this, &MainWindow::onNewTabTriggered);
    connect(m_tabManager, &TabManager::openSftpRequested, this, [this](const SessionConfig& cfg) {
        if (cfg.isRemoteSshOrSftp()) {
            openSftpSession(cfg);
        } else {
            auto sessions = ConfigManager::instance().sessions();
            for (const auto& s : sessions) {
                if (s.isRemoteSshOrSftp()) {
                    openSftpSession(s);
                    return;
                }
            }
            openSftpSession(SessionConfig());
        }
    });
    connect(m_tabManager, &TabManager::importSshConfigRequested, this, [this]() {
        SshConfigImportDialog dlg(QString(), this);
        if (dlg.exec() == QDialog::Accepted) {
            int count = SshConfigImportDialog::applyImport(dlg, this);
            if (count > 0 && m_navigator) {
                m_navigator->refreshTree();
                statusBar()->showMessage(QString("Imported %1 host(s) into '%2'.").arg(count).arg(dlg.targetFolder()), 4000);
            }
        }
    });
    connect(m_tabManager, &TabManager::openWorkspaceRequested, this, [this](const QString& workspaceId) {
        WorkspaceConfig ws = ConfigManager::instance().getWorkspace(workspaceId);
        if (!ws.id.isEmpty()) {
            m_tabManager->restoreWorkspace(ws);
            m_activeWorkspaceId = ws.id;
            m_workspaceDirty = false;
            updateWindowTitle();
            statusBar()->showMessage(QString("Workspace '%1' opened.").arg(ws.name), 4000);
        }
    });
    connect(m_tabManager, &TabManager::workspaceModified, this, [this]() {
        if (!m_activeWorkspaceId.isEmpty() && !m_workspaceDirty &&
            ConfigManager::instance().hasWorkspace(m_activeWorkspaceId)) {
            m_workspaceDirty = true;
            updateWindowTitle();
        }
    });

    // Docking Options
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks);
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    // Left Navigator Dock
    m_navigatorDock = new QDockWidget("SESSIONS", this);
    m_navigatorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_navigatorDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

    m_navigator = new SessionNavigator(m_navigatorDock);
    connect(m_navigator, &SessionNavigator::sessionConnectRequested, this, &MainWindow::onSessionConnectRequested);
    m_navigatorDock->setWidget(m_navigator);

    addDockWidget(Qt::LeftDockWidgetArea, m_navigatorDock);

    setupMenuBar();
    setupToolBar();
    setupStatusBar();
}

void MainWindow::setupMenuBar() {
    auto menuBar = this->menuBar();

    // File Menu
    auto fileMenu = menuBar->addMenu("&File");
    m_newTabAct = new QAction(IconHelper::newTabIcon(), "New &Tab", this);
    m_newTabAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), QKeySequence(Qt::CTRL | Qt::Key_T)});
    m_newTabAct->setToolTip("Open New Tab (Ctrl+Shift+T / Ctrl+T)");
    connect(m_newTabAct, &QAction::triggered, this, &MainWindow::onNewTabTriggered);
    fileMenu->addAction(m_newTabAct);

    m_newLocalTabAct = new QAction(IconHelper::localIcon(), "New &Local Terminal", this);
    m_newLocalTabAct->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_T));
    m_newLocalTabAct->setToolTip("Open New Local Terminal (Ctrl+Alt+T)");
    connect(m_newLocalTabAct, &QAction::triggered, this, &MainWindow::onNewLocalTerminalTriggered);
    fileMenu->addAction(m_newLocalTabAct);

    auto welcomeAct = new QAction(IconHelper::appIcon(), "&Welcome Screen", this);
    welcomeAct->setToolTip("Open Welcome Screen");
    connect(welcomeAct, &QAction::triggered, this, [this]() {
        m_tabManager->showWelcomeTab();
    });
    fileMenu->addAction(welcomeAct);

    m_closeAct = new QAction(IconHelper::closeIcon(), "&Close Pane / Tab", this);
    m_closeAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W), QKeySequence(Qt::CTRL | Qt::Key_W)});
    m_closeAct->setToolTip("Close Current Pane or Tab (Ctrl+Shift+W / Ctrl+W)");
    connect(m_closeAct, &QAction::triggered, this, [this]() {
        auto pane = m_tabManager->activePane();
        auto container = m_tabManager->activeContainer();
        if (container && pane) {
            container->removePane(pane);
        }
    });
    fileMenu->addAction(m_closeAct);
    fileMenu->addSeparator();

    // Session File Management
    m_newSessionFileAct = fileMenu->addAction(IconHelper::plusIcon(), "&New Session File...", this, &MainWindow::onNewSessionFileTriggered);
    m_openSessionFileAct = fileMenu->addAction(IconHelper::folderIcon(), "&Open Session File...", this, &MainWindow::onOpenSessionFileTriggered, QKeySequence::Open);
    m_saveSessionFileAsAct = fileMenu->addAction(IconHelper::editIcon(), "&Save Session File As...", this, &MainWindow::onSaveSessionFileAsTriggered, QKeySequence::SaveAs);
    m_sessionSecurityAct = fileMenu->addAction(IconHelper::sshIcon(), "Session File &Security / Password...", this, &MainWindow::onSessionSecurityTriggered);
    fileMenu->addAction(IconHelper::lockIcon(), "Embedded Key &Vault...", this, &MainWindow::onEmbeddedKeyVaultTriggered);
    fileMenu->addSeparator();

    auto wsMenu = fileMenu->addMenu(IconHelper::layoutIcon(), "&Workspace");
    connect(wsMenu, &QMenu::aboutToShow, this, [this, wsMenu]() {
        wsMenu->clear();
        const auto workspaces = ConfigManager::instance().workspaces();
        if (workspaces.isEmpty()) {
            auto emptyAct = wsMenu->addAction("(No saved workspaces)");
            emptyAct->setEnabled(false);
        } else {
            for (const auto& ws : workspaces) {
                QAction* act = wsMenu->addAction(
                    IconHelper::layoutIcon(),
                    QString("%1 (%2 tab(s))").arg(ws.name).arg(ws.tabs.size()),
                    this,
                    [this, wsId = ws.id]() {
                        WorkspaceConfig target = ConfigManager::instance().getWorkspace(wsId);
                        if (!target.tabs.isEmpty() && m_tabManager) {
                            m_tabManager->restoreWorkspace(target);
                            m_activeWorkspaceId = target.id;
                            m_workspaceDirty = false;
                            updateWindowTitle();
                            statusBar()->showMessage(QString("Workspace '%1' opened.").arg(target.name), 4000);
                        }
                    });
                act->setCheckable(true);
                act->setChecked(ws.id == m_activeWorkspaceId);
            }
        }
        wsMenu->addSeparator();
        wsMenu->addAction("&Save", this, &MainWindow::onSaveWorkspaceTriggered);
        wsMenu->addAction("Save &As...", this, &MainWindow::onSaveWorkspaceAsTriggered);
        wsMenu->addSeparator();
        wsMenu->addAction(IconHelper::settingsIcon(), "&Manage Workspaces...", this, &MainWindow::onManageWorkspacesTriggered);
    });
    fileMenu->addSeparator();

    m_preferencesAct = fileMenu->addAction(IconHelper::settingsIcon(), "&Preferences...", this, [this]() {
        onPreferencesTriggered(PreferencesTab::General);
    }, QKeySequence::Preferences);
    m_appConfigAct = m_preferencesAct;
    fileMenu->addAction(IconHelper::sshIcon(), "&Import OpenSSH Config...", this, [this]() {
        if (m_navigator) {
            m_navigator->onImportSshConfigTriggered();
        }
    }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    fileMenu->addSeparator();
    fileMenu->addAction("E&xit", this, &QWidget::close, QKeySequence::Quit);

    // Edit Menu
    auto editMenu = menuBar->addMenu("&Edit");
    editMenu->addAction("&Copy (Ctrl+Shift+C)", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane && pane->terminalWidget()) pane->terminalWidget()->copySelectionToClipboard();
    }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    editMenu->addAction("&Paste (Ctrl+Shift+V)", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane && pane->terminalWidget()) pane->terminalWidget()->pasteFromClipboard();
    }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    editMenu->addAction("Select &All", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane && pane->terminalWidget()) pane->terminalWidget()->selectAll();
    });
    editMenu->addAction("Clear &Buffer", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane && pane->terminalWidget()) pane->terminalWidget()->clearScreen();
    });

    // View Menu
    auto viewMenu = menuBar->addMenu("&View");
    m_navAct = new QAction(IconHelper::sidebarIcon(), "Toggle &Navigator Sidebar", this);
    m_navAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    m_navAct->setToolTip("Toggle Session Navigator (Ctrl+B)");
    connect(m_navAct, &QAction::triggered, this, [this]() {
        m_navigatorDock->setVisible(!m_navigatorDock->isVisible());
    });
    viewMenu->addAction(m_navAct);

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
    addThemeAction("Solarized Dark", ThemePreset::SolarizedDark);
    addThemeAction("Dracula", ThemePreset::Dracula);
    themeMenu->addSeparator();
    auto customizeThemeAct = themeMenu->addAction("Customize Theme & Fonts...", this, [this]() {
        onPreferencesTriggered(PreferencesTab::Appearance);
    });
    customizeThemeAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    themeMenu->addSeparator();
    themeMenu->addAction("Load Custom Theme JSON...", this, [this]() {
        QString file = QFileDialog::getOpenFileName(this, "Select Theme JSON", QString(), "JSON Files (*.json)");
        if (!file.isEmpty()) {
            if (Theme::loadTheme(file)) {
                applyCurrentTheme();
            }
        }
    });

    viewMenu->addSeparator();

    m_zoomInAct = new QAction("Zoom &In", this);
    m_zoomInAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal)});
    connect(m_zoomInAct, &QAction::triggered, this, [this]() {
        auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (pane && pane->terminalWidget()) {
            pane->terminalWidget()->zoomIn();
        }
    });
    viewMenu->addAction(m_zoomInAct);

    m_zoomOutAct = new QAction("Zoom &Out", this);
    m_zoomOutAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    connect(m_zoomOutAct, &QAction::triggered, this, [this]() {
        auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (pane && pane->terminalWidget()) {
            pane->terminalWidget()->zoomOut();
        }
    });
    viewMenu->addAction(m_zoomOutAct);

    m_zoomResetAct = new QAction("&Reset Zoom", this);
    m_zoomResetAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(m_zoomResetAct, &QAction::triggered, this, [this]() {
        auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (pane && pane->terminalWidget()) {
            pane->terminalWidget()->resetZoom();
        }
    });
    viewMenu->addAction(m_zoomResetAct);

    viewMenu->addSeparator();
    m_terminalFontAct = new QAction("&Terminal Font...", this);
    connect(m_terminalFontAct, &QAction::triggered, this, [this]() {
        onPreferencesTriggered(PreferencesTab::Terminal);
    });
    viewMenu->addAction(m_terminalFontAct);

    // Tiling Menu
    auto tilingMenu = menuBar->addMenu("&Tiling");
    m_dupAct = new QAction(IconHelper::duplicateIcon(), "&Duplicate Current Pane", this);
    m_dupAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    m_dupAct->setToolTip("Duplicate Active Pane (Ctrl+Shift+D)");
    connect(m_dupAct, &QAction::triggered, this, &MainWindow::onDuplicatePaneTriggered);
    tilingMenu->addAction(m_dupAct);

    m_splitVAct = new QAction(IconHelper::splitVerticalIcon(), "Split &Vertically (Side-by-Side)", this);
    m_splitVAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));
    m_splitVAct->setToolTip("Split Vertically Side-by-Side (Ctrl+Shift+E)");
    connect(m_splitVAct, &QAction::triggered, this, &MainWindow::onSplitVerticalTriggered);
    tilingMenu->addAction(m_splitVAct);

    m_splitHAct = new QAction(IconHelper::splitHorizontalIcon(), "Split &Horizontally (Top/Bottom)", this);
    m_splitHAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m_splitHAct->setToolTip("Split Horizontally Top/Bottom (Ctrl+Shift+O)");
    connect(m_splitHAct, &QAction::triggered, this, &MainWindow::onSplitHorizontalTriggered);
    tilingMenu->addAction(m_splitHAct);

    tilingMenu->addSeparator();
    m_singlePaneAct = tilingMenu->addAction(IconHelper::singlePaneIcon(), "Single Pane", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Single); });
    m_splitVLayoutAct = tilingMenu->addAction(IconHelper::splitVerticalIcon(), "2 Panes (Vertical Split)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::SplitVertical); });
    m_splitHLayoutAct = tilingMenu->addAction(IconHelper::splitHorizontalIcon(), "2 Panes (Horizontal Split)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::SplitHorizontal); });
    m_grid2x2Act = tilingMenu->addAction(IconHelper::grid2x2Icon(), "4 Panes (2x2 Grid)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Grid2x2); });
    m_onePlusTwoAct = tilingMenu->addAction(IconHelper::onePlusTwoIcon(), "3 Panes (1+2 Layout)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::OnePlusTwo); });
    m_freeTilingAct = tilingMenu->addAction(IconHelper::layoutIcon(), "Free Tiling (Custom Splits)", this, [this]() { m_tabManager->applyTilingToActiveTab(TilingMethod::Custom); });

    // Session Menu
    auto sessionMenu = menuBar->addMenu("&Session");
    m_logAct = new QAction(IconHelper::logIcon(), "Start / Stop &Logging...", this);
    m_logAct->setShortcut(QKeySequence(Qt::ALT | Qt::Key_L));
    m_logAct->setToolTip("Start / Stop Logging (Alt+L)");
    connect(m_logAct, &QAction::triggered, this, &MainWindow::onLogActionTriggered);
    sessionMenu->addAction(m_logAct);
    sessionMenu->addSeparator();
    sessionMenu->addAction("&Disconnect", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->disconnectSession();
    });
    sessionMenu->addAction(IconHelper::refreshIcon(), "&Reconnect", this, [this]() {
        auto pane = m_tabManager->activePane();
        if (pane) pane->connectSession();
    });

    // Tools Menu
    auto toolsMenu = menuBar->addMenu("&Tools");
    toolsMenu->addAction(IconHelper::sftpIcon(), "Open &SFTP File Browser...", this, [this]() {
        auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (pane && pane->config().isRemoteSshOrSftp()) {
            openSftpSession(pane->config());
        } else {
            auto sessions = ConfigManager::instance().sessions();
            QStringList sshNames;
            QList<SessionConfig> sshConfigs;
            for (const auto& s : sessions) {
                if (s.isRemoteSshOrSftp()) {
                    sshNames.append(s.name + " (" + s.host + ")");
                    sshConfigs.append(s);
                }
            }
            if (!sshConfigs.isEmpty()) {
                bool ok = false;
                QString choice = QInputDialog::getItem(this, "Open SFTP File Browser", "Select Remote Session:", sshNames, 0, false, &ok);
                if (ok && !choice.isEmpty()) {
                    int idx = sshNames.indexOf(choice);
                    if (idx >= 0 && idx < sshConfigs.size()) {
                        openSftpSession(sshConfigs[idx]);
                    }
                }
            } else {
                QMessageBox::information(this, "SFTP File Browser", "No active or saved SSH sessions available. Please configure an SSH session first.");
            }
        }
    }, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S));
    toolsMenu->addAction(IconHelper::logIcon(), "Application &Logs", this, [this]() {
        m_tabManager->showAppLogTab();
    });

    // Help Menu
    auto helpMenu = menuBar->addMenu("&Help");
    helpMenu->addAction(IconHelper::appIcon(), "&Welcome Screen", this, [this]() {
        m_tabManager->showWelcomeTab();
    });
    helpMenu->addAction(IconHelper::logIcon(), "Application &Logs", this, [this]() {
        m_tabManager->showAppLogTab();
    });
    helpMenu->addAction("&About NiceTerm...", this, &MainWindow::onAboutTriggered);
}

void MainWindow::setupToolBar() {
    auto toolBar = addToolBar("Main Toolbar");
    toolBar->setMovable(false);
    toolBar->setIconSize(QSize(18, 18));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // New Tab
    toolBar->addAction(m_newTabAct);

    // New Local Terminal
    toolBar->addAction(m_newLocalTabAct);

    toolBar->addSeparator();

    // Duplicate Pane
    toolBar->addAction(m_dupAct);

    // Split Vertical
    toolBar->addAction(m_splitVAct);

    // Split Horizontal
    toolBar->addAction(m_splitHAct);

    // Tiling Layout Picker Button with Menu
    m_layoutBtn = new QToolButton(toolBar);
    m_layoutBtn->setIcon(IconHelper::layoutIcon());
    m_layoutBtn->setIconSize(QSize(18, 18));
    m_layoutBtn->setToolTip("Choose Tiling Layout");
    m_layoutBtn->setPopupMode(QToolButton::InstantPopup);
    m_layoutBtn->setAutoRaise(true);

    auto layoutMenu = new QMenu(m_layoutBtn);
    layoutMenu->addAction(m_singlePaneAct);
    layoutMenu->addAction(m_splitVLayoutAct);
    layoutMenu->addAction(m_splitHLayoutAct);
    layoutMenu->addAction(m_grid2x2Act);
    layoutMenu->addAction(m_onePlusTwoAct);
    layoutMenu->addAction(m_freeTilingAct);
    m_layoutBtn->setMenu(layoutMenu);
    toolBar->addWidget(m_layoutBtn);

    toolBar->addSeparator();

    // Session Log Toggle Button (Single flat button, context-aware)
    toolBar->addAction(m_logAct);

    // Toggle Navigator
    toolBar->addAction(m_navAct);

    toolBar->addSeparator();

    // SFTP Browser Toolbar Action
    toolBar->addAction(IconHelper::sftpIcon(), "Open SFTP File Browser (Ctrl+Alt+S)", this, [this]() {
        auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (pane && pane->config().isRemoteSshOrSftp()) {
            openSftpSession(pane->config());
        } else {
            auto sessions = ConfigManager::instance().sessions();
            for (const auto& s : sessions) {
                if (s.isRemoteSshOrSftp()) {
                    openSftpSession(s);
                    return;
                }
            }
            QMessageBox::information(this, "SFTP File Browser", "No active or saved SSH sessions available.");
        }
    });

    // Preferences Toolbar Action
    toolBar->addAction(IconHelper::settingsIcon(), "Preferences (Ctrl+,)", this, [this]() {
        onPreferencesTriggered(PreferencesTab::General);
    });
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
    cfg.name = "Local Terminal";
    cfg.protocol = "Local";
    cfg.localShell = LocalBackend::defaultShell();
    cfg.workingDirectory = QDir::homePath();
    cfg.fontFamily = AppConfig::instance().font.terminalFontFamily;
    cfg.fontSize = AppConfig::instance().font.terminalFontSize;
    cfg.colorScheme = AppConfig::instance().theme;
    m_tabManager->createTabWithSession(cfg);
}

void MainWindow::onNewLocalTerminalTriggered() {
    SessionConfig cfg;
    cfg.name = "Local Terminal";
    cfg.protocol = "Local";
    cfg.localShell = LocalBackend::defaultShell();
    cfg.workingDirectory = QDir::homePath();
    cfg.fontFamily = AppConfig::instance().font.terminalFontFamily;
    cfg.fontSize = AppConfig::instance().font.terminalFontSize;
    cfg.colorScheme = AppConfig::instance().theme;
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

SftpBrowserWidget* MainWindow::openSftpSession(const SessionConfig& config, bool asDock) {
    Q_UNUSED(asDock);
    return m_tabManager ? m_tabManager->openSftpTab(config) : nullptr;
}

void MainWindow::onSessionConnectRequested(const SessionConfig& config, ConnectMode mode) {
    if (config.protocol == "SFTP") {
        openSftpSession(config);
        return;
    }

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
    if (!m_statusDot || !m_statusSessionLabel || !m_statusDimensionsLabel || !m_statusLoggingLabel) {
        return;
    }
    if (!pane) {
        m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Idle));
        m_statusSessionLabel->setText("No active session");
        m_statusDimensionsLabel->setText("-");
        m_statusLoggingLabel->setText("Log: Off");
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(false));
        return;
    }

    SessionConfig cfg = pane->config();
    bool connected = pane->isSftpPane() || (pane->backend() && pane->backend()->isConnected());
    m_statusDot->setStyleSheet(Theme::statusDotStyle(connected ? StatusState::Connected : StatusState::Disconnected));

    QString connDetails;
    if (cfg.protocol == "Serial") {
        connDetails = QString("%1 (%2 baud)").arg(cfg.portName.isEmpty() ? "Serial" : cfg.portName).arg(cfg.baudRate);
    } else if (cfg.protocol == "Local") {
        QFileInfo fi(cfg.localShell.isEmpty() ? LocalBackend::defaultShell() : cfg.localShell);
        connDetails = fi.fileName();
    } else if (cfg.protocol == "SSH") {
        connDetails = QString("%1:%2").arg(cfg.host).arg(cfg.port);
    } else {
        connDetails = cfg.host;
    }

    if (cfg.protocol == "Local") {
        m_statusSessionLabel->setText(QString("%1 — %2 (Local Shell)").arg(cfg.name, connDetails));
    } else {
        m_statusSessionLabel->setText(QString("%1 — %2 (%3)").arg(cfg.name, connDetails, cfg.protocol));
    }
    if (pane->terminalWidget()) {
        m_statusDimensionsLabel->setText(QString("%1 × %2").arg(pane->terminalWidget()->terminalCols()).arg(pane->terminalWidget()->terminalRows()));
    } else {
        m_statusDimensionsLabel->setText("SFTP");
    }

    if (pane->logger() && pane->isIndividualLogging() && pane->isTabLogging()) {
        m_statusLoggingLabel->setText(QString("● REC ALL (%1 KB)")
            .arg(pane->logger()->bytesWritten() / 1024));
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(true));
    } else if (pane->logger() && pane->isTabLogging()) {
        m_statusLoggingLabel->setText(QString("● REC TAB (%1 KB)")
            .arg(pane->logger()->bytesWritten("tab_logging") / 1024));
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(true));
    } else if (pane->logger() && pane->isIndividualLogging()) {
        m_statusLoggingLabel->setText(QString("● REC (%1 KB)")
            .arg(pane->logger()->bytesWritten("individual") / 1024));
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(true));
    } else {
        m_statusLoggingLabel->setText("Log: Off");
        m_statusLoggingLabel->setStyleSheet(Theme::statusBarRecordingStyle(false));
    }
}

void MainWindow::applyThemePreset(ThemePreset preset) {
    Theme::applyPreset(preset);
    AppConfig::instance().theme = Theme::presetToString(preset);
    AppConfig::instance().save();
    Theme::saveTheme(Theme::defaultThemePath());
    applyCurrentTheme();
}

void MainWindow::applyCurrentTheme() {
    QString qss = Theme::getDarkStyleSheet();
    if (qApp) {
        if (!styleSheet().isEmpty()) {
            setStyleSheet(QString());
        }
        // Detach active QStyleSheetStyle before mutating application font/palette in Qt 6
        if (!qApp->styleSheet().isEmpty()) {
            qApp->setStyleSheet(QString());
        }
        qApp->setFont(Theme::defaultGuiFont());
        qApp->setPalette(Theme::buildPalette());
        QFont tipFont = Theme::defaultGuiFont();
        tipFont.setPointSize(qMax(8, tipFont.pointSize() > 0 ? tipFont.pointSize() - 1 : 9));
        QToolTip::setFont(tipFont);
        qApp->setStyleSheet(qss);
    } else {
        setStyleSheet(qss);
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
    if (m_closeAct) m_closeAct->setIcon(IconHelper::closeIcon());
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
    if (m_preferencesAct) m_preferencesAct->setIcon(IconHelper::settingsIcon());
    if (m_appConfigAct) m_appConfigAct->setIcon(IconHelper::settingsIcon());
    if (m_newSessionFileAct) m_newSessionFileAct->setIcon(IconHelper::plusIcon());
    if (m_openSessionFileAct) m_openSessionFileAct->setIcon(IconHelper::folderIcon());
    if (m_saveSessionFileAsAct) m_saveSessionFileAsAct->setIcon(IconHelper::editIcon());
    if (m_sessionSecurityAct) m_sessionSecurityAct->setIcon(IconHelper::sshIcon());
    if (m_navAct) m_navAct->setIcon(IconHelper::sidebarIcon());
    updateLoggingUiState();
}

void MainWindow::onLogActionTriggered() {
    auto container = m_tabManager ? m_tabManager->activeContainer() : nullptr;
    if (!container) return;

    if (container->paneCount() <= 1) {
        // Active tab has only one pane: record only that pane
        auto pane = container->activePane();
        if (pane) {
            pane->toggleLogging();
        }
    } else {
        // Active tab has multiple panes: record ALL of them
        if (container->isTabLoggingActive()) {
            container->stopTabLogging();
        } else {
            container->startTabLogging();
        }
    }
    updateLoggingUiState();
}

void MainWindow::updateLoggingUiState() {
    auto container = m_tabManager ? m_tabManager->activeContainer() : nullptr;
    auto pane = m_tabManager ? m_tabManager->activePane() : nullptr;

    bool isLogging = false;
    if (container) {
        if (container->paneCount() > 1) {
            isLogging = container->isTabLoggingActive();
        } else if (pane) {
            isLogging = pane->isIndividualLogging() || pane->isTabLogging();
        }
    }

    if (m_logAct) {
        if (isLogging) {
            m_logAct->setIcon(IconHelper::logActiveIcon());
            m_logAct->setText("Stop Logging");
            if (container && container->paneCount() > 1) {
                m_logAct->setToolTip("Stop Logging All Panes (Alt+L)");
            } else {
                m_logAct->setToolTip("Stop Logging Active Pane (Alt+L)");
            }
        } else {
            m_logAct->setIcon(IconHelper::logIcon());
            m_logAct->setText("Start Logging");
            if (container && container->paneCount() > 1) {
                m_logAct->setToolTip("Start Logging All Panes (Alt+L)");
            } else {
                m_logAct->setToolTip("Start Logging Active Pane (Alt+L)");
            }
        }
    }

    if (pane) {
        onActivePaneChanged(pane);
    }
}

void MainWindow::onPreferencesTriggered(PreferencesTab tab) {
    PreferencesDialog dlg(this, tab);
    connect(&dlg, &PreferencesDialog::preferencesApplied, this, &MainWindow::applyCurrentTheme, Qt::QueuedConnection);
    dlg.exec();
}

void MainWindow::onLoggingConfigTriggered() {
    onPreferencesTriggered(PreferencesTab::Logging);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride) {
        QWidget* focused = QApplication::focusWidget();
        auto activePane = m_tabManager ? m_tabManager->activePane() : nullptr;
        if (activePane && activePane->terminalWidget()) {
            if (focused == activePane->terminalWidget() || activePane->isAncestorOf(focused)) {
                auto* ke = static_cast<QKeyEvent*>(event);
                if (activePane->terminalWidget()->shouldSendToTerminal(ke)) {
                    event->accept();
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onAboutTriggered() {
    QString aboutText = QString(
        "<h3>NiceTerm v%1</h3>"
        "<p><b>Version:</b> %2</p>"
        "<p><b>Build / Git:</b> %3</p>"
        "<p><b>Qt Runtime:</b> %4</p>"
        "<p>Modern Cross-Platform Terminal Emulator for SSH, Serial (UART), and Local Shells.</p>"
        "<ul>"
        "<li><b>Tiling:</b> Tabs consolidate Panes with Single, Vertical, Horizontal, Grid, and 1+2 layouts.</li>"
        "<li><b>Protocols:</b> SSH with ProxyJump/ProxyCommand/2FA, Serial (UART) with DTR/RTS and Break signals.</li>"
        "<li><b>Duplication:</b> Instant duplicate pane with identical session settings.</li>"
        "<li><b>Navigator:</b> Hierarchical folders and session configurations with search filter.</li>"
        "<li><b>Logging:</b> Tera Term-style logging (Plain, Raw, Timestamped).</li>"
        "<li><b>Engine:</b> Double-buffered VT100 / xterm-256color terminal engine.</li>"
        "</ul>"
        "<p style='color: gray;'>Copyright &copy; 2026 NiceTerm Project. All rights reserved.</p>"
    ).arg(NICETERM_VERSION_STRING)
     .arg(NICETERM_VERSION_STRING)
     .arg(NICETERM_GIT_HASH)
     .arg(qVersion());

    QMessageBox::about(this, "About NiceTerm", aboutText);
}

bool MainWindow::initSessionConfig() {
    auto& appCfg = AppConfig::instance();
    appCfg.load();
    QString sessionPath = appCfg.sessionConfigPath;
    if (sessionPath.isEmpty()) {
        sessionPath = AppConfig::defaultSessionsPath();
    }

    // In automated tests or non-interactive environments, load directly without modal popups
    bool isTestMode = QCoreApplication::applicationFilePath().contains("test_") ||
                      qEnvironmentVariableIsSet("NICETERM_NON_INTERACTIVE") ||
                      qEnvironmentVariableIsSet("CTEST_INTERACTIVE_DEBUG_MODE");
    if (isTestMode) {
        ConfigManager::instance().load(sessionPath);
        updateWindowTitle();
        return true;
    }

    bool fileExists = QFile::exists(sessionPath);
    if (fileExists) {
        if (ConfigManager::instance().isFileEncrypted(sessionPath)) {
            SessionUnlockDialog dlg(sessionPath, this);
            if (dlg.exec() == QDialog::Accepted) {
                if (!ConfigManager::instance().load(sessionPath, dlg.enteredPassphrase())) {
                    QMessageBox::critical(this, "Error", "Failed to unlock session file.");
                    return promptSessionSetup(sessionPath);
                }
            } else if (dlg.actionResult() == SessionUnlockDialog::OpenAnother ||
                       dlg.actionResult() == SessionUnlockDialog::CreateNew) {
                return promptSessionSetup(sessionPath);
            } else {
                return false;
            }
        } else {
            if (!ConfigManager::instance().load(sessionPath)) {
                return promptSessionSetup(sessionPath);
            }
        }
    } else {
        return promptSessionSetup(sessionPath);
    }

    updateWindowTitle();
    if (m_navigator) {
        m_navigator->refreshTree();
    }
    return true;
}

bool MainWindow::promptSessionSetup(const QString& missingPath) {
    SessionSetupDialog dlg(missingPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        QString path = dlg.selectedFilePath();
        QString pass = dlg.enteredPassphrase();
        AppConfig::instance().sessionConfigPath = path;
        AppConfig::instance().save();

        ConfigManager::instance().load(path, pass);
        updateWindowTitle();
        if (m_navigator) {
            m_navigator->refreshTree();
        }
        return true;
    }
    return false;
}

void MainWindow::updateWindowTitle() {
    QString currentPath = ConfigManager::instance().currentFilePath();
    QFileInfo fi(currentPath);
    QString lockStatus = ConfigManager::instance().isFileLocked() ? " [Locked]" : "";
    QString wsSuffix;
    if (!m_activeWorkspaceId.isEmpty() && ConfigManager::instance().hasWorkspace(m_activeWorkspaceId)) {
        QString dirtyStar = m_workspaceDirty ? "*" : "";
        wsSuffix = QString(" [Workspace: %1%2]").arg(ConfigManager::instance().getWorkspace(m_activeWorkspaceId).name, dirtyStar);
    }
    setWindowTitle(QString("NiceTerm — %1%2%3").arg(fi.fileName(), lockStatus, wsSuffix));
}

void MainWindow::onNewSessionFileTriggered() {
    SessionSetupDialog dlg(QString(), this);
    if (dlg.exec() == QDialog::Accepted) {
        QString path = dlg.selectedFilePath();
        QString pass = dlg.enteredPassphrase();
        AppConfig::instance().sessionConfigPath = path;
        AppConfig::instance().save();

        ConfigManager::instance().load(path, pass);
        updateWindowTitle();
        if (m_navigator) {
            m_navigator->refreshTree();
        }
    }
}

void MainWindow::onOpenSessionFileTriggered() {
    QString path = QFileDialog::getOpenFileName(this, "Open Session File",
                                               QDir::homePath(),
                                               "JSON Files (*.json);;All Files (*)");
    if (path.isEmpty()) return;

    QString pass;
    if (ConfigManager::instance().isFileEncrypted(path)) {
        SessionUnlockDialog dlg(path, this);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }
        pass = dlg.enteredPassphrase();
    }

    if (ConfigManager::instance().load(path, pass)) {
        AppConfig::instance().sessionConfigPath = path;
        AppConfig::instance().save();
        updateWindowTitle();
        if (m_navigator) {
            m_navigator->refreshTree();
        }
    } else {
        QMessageBox::warning(this, "Open Failed", "Failed to load session configuration file.");
    }
}

void MainWindow::onSaveSessionFileAsTriggered() {
    QString path = QFileDialog::getSaveFileName(this, "Save Session File As",
                                               ConfigManager::instance().currentFilePath(),
                                               "JSON Files (*.json)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".json", Qt::CaseInsensitive)) {
        path += ".json";
    }

    QDialog saveDlg(this);
    saveDlg.setWindowTitle("Save Session File Options");
    auto layout = new QVBoxLayout(&saveDlg);

    auto checkLock = new QCheckBox("Lock with password protection", &saveDlg);
    checkLock->setChecked(ConfigManager::instance().isFileLocked());

    auto passForm = new QFormLayout();
    auto passEdit = new QLineEdit(&saveDlg);
    passEdit->setEchoMode(QLineEdit::Password);
    passEdit->setText(ConfigManager::instance().filePassphrase());
    passEdit->setEnabled(checkLock->isChecked());

    passForm->addRow("Password:", passEdit);
    layout->addWidget(checkLock);
    layout->addLayout(passForm);

    connect(checkLock, &QCheckBox::toggled, passEdit, &QWidget::setEnabled);

    auto btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &saveDlg);
    connect(btnBox, &QDialogButtonBox::accepted, &saveDlg, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, &saveDlg, &QDialog::reject);
    layout->addWidget(btnBox);

    if (saveDlg.exec() == QDialog::Accepted) {
        QString pass = checkLock->isChecked() ? passEdit->text() : QString();
        if (checkLock->isChecked() && pass.isEmpty()) {
            QMessageBox::warning(this, "Save Failed", "Password cannot be empty when lock is enabled.");
            return;
        }
        if (ConfigManager::instance().save(path, pass)) {
            AppConfig::instance().sessionConfigPath = path;
            AppConfig::instance().save();
            updateWindowTitle();
            QMessageBox::information(this, "Saved", QString("Session file saved to:\n%1").arg(path));
        } else {
            QMessageBox::critical(this, "Error", "Failed to save session file.");
        }
    }
}

void MainWindow::onSessionSecurityTriggered() {
    bool isLocked = ConfigManager::instance().isFileLocked();

    QDialog secDlg(this);
    secDlg.setWindowTitle("Session File Security");
    secDlg.setMinimumWidth(380);
    auto layout = new QVBoxLayout(&secDlg);

    auto statusLabel = new QLabel(QString("Current Status: <b>%1</b>")
        .arg(isLocked ? "Password Protected (Locked)" : "Plain JSON (Unlocked)"), &secDlg);
    statusLabel->setTextFormat(Qt::RichText);
    layout->addWidget(statusLabel);

    auto form = new QFormLayout();
    QLineEdit* curPassEdit = nullptr;
    if (isLocked) {
        curPassEdit = new QLineEdit(&secDlg);
        curPassEdit->setEchoMode(QLineEdit::Password);
        form->addRow("Current Password:", curPassEdit);
    }

    auto newPassEdit = new QLineEdit(&secDlg);
    newPassEdit->setEchoMode(QLineEdit::Password);
    newPassEdit->setPlaceholderText(isLocked ? "Leave empty to remove password" : "Enter new password");

    auto confirmPassEdit = new QLineEdit(&secDlg);
    confirmPassEdit->setEchoMode(QLineEdit::Password);
    confirmPassEdit->setPlaceholderText("Confirm new password");

    form->addRow("New Password:", newPassEdit);
    form->addRow("Confirm Password:", confirmPassEdit);
    layout->addLayout(form);

    auto btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &secDlg);
    connect(btnBox, &QDialogButtonBox::accepted, &secDlg, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, &secDlg, &QDialog::reject);
    layout->addWidget(btnBox);

    if (secDlg.exec() == QDialog::Accepted) {
        if (isLocked) {
            if (curPassEdit->text() != ConfigManager::instance().filePassphrase()) {
                QMessageBox::warning(this, "Security Error", "Current password does not match.");
                return;
            }
        }

        QString newPass = newPassEdit->text();
        QString confirmPass = confirmPassEdit->text();

        if (newPass != confirmPass) {
            QMessageBox::warning(this, "Security Error", "New passwords do not match.");
            return;
        }

        if (newPass.isEmpty()) {
            ConfigManager::instance().setFileLocked(false);
            ConfigManager::instance().clearFilePassphrase();
            ConfigManager::instance().save();
            updateWindowTitle();
            QMessageBox::information(this, "Security Updated", "Session file lock removed. File is now saved as plain JSON.");
        } else {
            ConfigManager::instance().setFilePassphrase(newPass);
            ConfigManager::instance().save();
            updateWindowTitle();
            QMessageBox::information(this, "Security Updated", "Session file password successfully updated.");
        }
    }
}

void MainWindow::onEmbeddedKeyVaultTriggered() {
    KeyVaultDialog dlg(this);
    dlg.exec();
}

void MainWindow::onSaveWorkspaceTriggered() {
    if (!m_tabManager) return;

    if (m_activeWorkspaceId.isEmpty() || !ConfigManager::instance().hasWorkspace(m_activeWorkspaceId)) {
        onSaveWorkspaceAsTriggered();
        return;
    }

    WorkspaceConfig existing = ConfigManager::instance().getWorkspace(m_activeWorkspaceId);
    WorkspaceConfig ws = m_tabManager->exportWorkspace(existing.name);
    if (ws.tabs.isEmpty()) {
        QMessageBox::information(this, "Save Workspace", "There are no active session tabs to save.");
        return;
    }
    ws.id = existing.id;
    ConfigManager::instance().addOrUpdateWorkspace(ws);
    if (ConfigManager::instance().save()) {
        m_workspaceDirty = false;
        updateWindowTitle();
        statusBar()->showMessage(QString("Workspace '%1' saved (%2 tab(s), %3 pane(s)).")
            .arg(ws.name).arg(ws.tabs.size()).arg(ws.totalPaneCount()), 4000);
    }
}

void MainWindow::onSaveWorkspaceAsTriggered() {
    if (!m_tabManager) return;

    WorkspaceConfig probe = m_tabManager->exportWorkspace();
    if (probe.tabs.isEmpty()) {
        QMessageBox::information(this, "Save Workspace As", "There are no active session tabs to save.");
        return;
    }

    bool ok = false;
    QString defaultName = "Workspace";
    if (!m_activeWorkspaceId.isEmpty() && ConfigManager::instance().hasWorkspace(m_activeWorkspaceId)) {
        defaultName = ConfigManager::instance().getWorkspace(m_activeWorkspaceId).name;
    }
    QString name = QInputDialog::getText(this, "Save Workspace As", "Workspace name:", QLineEdit::Normal, defaultName, &ok).trimmed();
    if (!ok || name.isEmpty()) return;

    WorkspaceConfig ws = m_tabManager->exportWorkspace(name);
    for (const auto& existing : ConfigManager::instance().workspaces()) {
        if (existing.name.compare(name, Qt::CaseInsensitive) == 0) {
            auto btn = QMessageBox::question(this, "Overwrite Workspace",
                QString("A workspace named '%1' already exists. Overwrite it?").arg(existing.name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (btn != QMessageBox::Yes) return;
            ws.id = existing.id;
            break;
        }
    }

    ConfigManager::instance().addOrUpdateWorkspace(ws);
    if (ConfigManager::instance().save()) {
        m_activeWorkspaceId = ws.id;
        m_workspaceDirty = false;
        updateWindowTitle();
        statusBar()->showMessage(QString("Workspace '%1' saved (%2 tab(s), %3 pane(s)).")
            .arg(ws.name).arg(ws.tabs.size()).arg(ws.totalPaneCount()), 4000);
    }
}

void MainWindow::onManageWorkspacesTriggered() {
    QDialog dlg(this);
    dlg.setWindowTitle("Workspace Manager");
    dlg.setSizeGripEnabled(true);
    dlg.setMinimumSize(460, 320);
    dlg.resize(620, 380);

    auto layout = new QVBoxLayout(&dlg);
    auto list = new QListWidget(&dlg);
    auto reloadList = [&](const QString& selectId = QString()) {
        list->clear();
        const auto workspaces = ConfigManager::instance().workspaces();
        for (const auto& ws : workspaces) {
            QString activeTag = (ws.id == m_activeWorkspaceId) ? " [Active]" : "";
            auto item = new QListWidgetItem(
                QString("%1%2  (%3 tab%4, %5 pane%6)")
                    .arg(ws.name, activeTag)
                    .arg(ws.tabs.size()).arg(ws.tabs.size() == 1 ? "" : "s")
                    .arg(ws.totalPaneCount()).arg(ws.totalPaneCount() == 1 ? "" : "s"),
                list);
            item->setData(Qt::UserRole, ws.id);
            if (!selectId.isEmpty() && ws.id == selectId) {
                list->setCurrentItem(item);
            }
        }
        if (!list->currentItem() && list->count() > 0) {
            list->setCurrentRow(0);
        }
    };
    reloadList(m_activeWorkspaceId);
    layout->addWidget(list, 1);

    auto btnRow = new QHBoxLayout();
    auto openBtn = new QPushButton(IconHelper::layoutIcon(), "Open", &dlg);
    auto renameBtn = new QPushButton(IconHelper::editIcon(), "Rename", &dlg);
    auto duplicateBtn = new QPushButton(IconHelper::duplicateIcon(), "Duplicate", &dlg);
    auto deleteBtn = new QPushButton(IconHelper::trashIcon(), "Delete", &dlg);
    auto closeBtn = new QPushButton(IconHelper::closeIcon(), "Close", &dlg);
    openBtn->setDefault(true);

    auto updateButtons = [&]() {
        bool hasSel = (list->currentItem() != nullptr);
        openBtn->setEnabled(hasSel);
        renameBtn->setEnabled(hasSel);
        duplicateBtn->setEnabled(hasSel);
        deleteBtn->setEnabled(hasSel);
    };
    updateButtons();
    connect(list, &QListWidget::currentItemChanged, &dlg, [&](QListWidgetItem*, QListWidgetItem*) {
        updateButtons();
    });

    btnRow->addWidget(openBtn);
    btnRow->addWidget(renameBtn);
    btnRow->addWidget(duplicateBtn);
    btnRow->addWidget(deleteBtn);
    btnRow->addStretch();
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(openBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);

    connect(renameBtn, &QPushButton::clicked, &dlg, [&]() {
        auto cur = list->currentItem();
        if (!cur) return;
        QString wsId = cur->data(Qt::UserRole).toString();
        WorkspaceConfig ws = ConfigManager::instance().getWorkspace(wsId);
        if (ws.id.isEmpty()) return;

        bool ok = false;
        QString newName = QInputDialog::getText(&dlg, "Rename Workspace", "Workspace name:",
                                                QLineEdit::Normal, ws.name, &ok).trimmed();
        if (!ok || newName.isEmpty() || newName == ws.name) return;

        ws.name = newName;
        ConfigManager::instance().addOrUpdateWorkspace(ws);
        ConfigManager::instance().save();
        if (m_activeWorkspaceId == ws.id) {
            updateWindowTitle();
        }
        reloadList(ws.id);
        updateButtons();
    });

    connect(duplicateBtn, &QPushButton::clicked, &dlg, [&]() {
        auto cur = list->currentItem();
        if (!cur) return;
        QString wsId = cur->data(Qt::UserRole).toString();
        WorkspaceConfig src = ConfigManager::instance().getWorkspace(wsId);
        if (src.id.isEmpty()) return;

        WorkspaceConfig copy = src;
        copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        copy.name = src.name + " (Copy)";
        copy.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        ConfigManager::instance().addOrUpdateWorkspace(copy);
        ConfigManager::instance().save();
        reloadList(copy.id);
        updateButtons();
    });

    connect(deleteBtn, &QPushButton::clicked, &dlg, [&]() {
        auto cur = list->currentItem();
        if (!cur) return;
        QString wsId = cur->data(Qt::UserRole).toString();
        WorkspaceConfig ws = ConfigManager::instance().getWorkspace(wsId);
        if (QMessageBox::question(&dlg, "Delete Workspace",
                                  QString("Delete workspace '%1'?").arg(ws.name)) != QMessageBox::Yes) {
            return;
        }
        ConfigManager::instance().removeWorkspace(wsId);
        ConfigManager::instance().save();
        if (m_activeWorkspaceId == wsId) {
            m_activeWorkspaceId.clear();
            m_workspaceDirty = false;
            updateWindowTitle();
        }
        reloadList();
        updateButtons();
    });

    if (dlg.exec() == QDialog::Accepted) {
        auto cur = list->currentItem();
        if (!cur) return;
        QString wsId = cur->data(Qt::UserRole).toString();
        WorkspaceConfig ws = ConfigManager::instance().getWorkspace(wsId);
        if (!ws.tabs.isEmpty() && m_tabManager) {
            m_tabManager->restoreWorkspace(ws);
            m_activeWorkspaceId = ws.id;
            m_workspaceDirty = false;
            updateWindowTitle();
            statusBar()->showMessage(QString("Workspace '%1' opened.").arg(ws.name), 4000);
        }
    }
}

} // namespace NiceTerm
