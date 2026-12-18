#ifndef NICETERM_MAINWINDOW_H
#define NICETERM_MAINWINDOW_H

#include <QMainWindow>
#include <QDockWidget>
#include <QPointer>
#include <QLabel>
#include <QToolButton>
#include "TabManager.h"
#include "SessionNavigator.h"
#include "Theme.h"
#include "PreferencesDialog.h"

namespace NiceTerm {

class SftpBrowserWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

public slots:
    SftpBrowserWidget* openSftpSession(const SessionConfig& config, bool asDock = false);
    void onLogActionTriggered();
    void onLoggingConfigTriggered();
    void onPreferencesTriggered(PreferencesTab tab = PreferencesTab::General);
    void updateLoggingUiState();

private slots:
    void onNewTabTriggered();
    void onNewLocalTerminalTriggered();
    void onDuplicatePaneTriggered();
    void onSplitVerticalTriggered();
    void onSplitHorizontalTriggered();
    void onSessionConnectRequested(const SessionConfig& config, ConnectMode mode);
    void onActivePaneChanged(TerminalPane* pane);
    void onAboutTriggered();
    void applyThemePreset(ThemePreset preset);
    void applyCurrentTheme();

    bool initSessionConfig();
    bool promptSessionSetup(const QString& missingPath = QString());
    void updateWindowTitle();

    void onNewSessionFileTriggered();
    void onOpenSessionFileTriggered();
    void onSaveSessionFileAsTriggered();
    void onSessionSecurityTriggered();
    void onEmbeddedKeyVaultTriggered();
    void onSaveWorkspaceTriggered();
    void onSaveWorkspaceAsTriggered();
    void onManageWorkspacesTriggered();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupUi();
    void setupMenuBar();
    void setupToolBar();
    void setupStatusBar();

    TabManager* m_tabManager = nullptr;
    SessionNavigator* m_navigator = nullptr;
    QDockWidget* m_navigatorDock = nullptr;
    QToolButton* m_layoutBtn = nullptr;
    QAction* m_newTabAct = nullptr;
    QAction* m_newLocalTabAct = nullptr;
    QAction* m_closeAct = nullptr;
    QAction* m_dupAct = nullptr;
    QAction* m_splitVAct = nullptr;
    QAction* m_splitHAct = nullptr;
    QAction* m_singlePaneAct = nullptr;
    QAction* m_splitVLayoutAct = nullptr;
    QAction* m_splitHLayoutAct = nullptr;
    QAction* m_grid2x2Act = nullptr;
    QAction* m_onePlusTwoAct = nullptr;
    QAction* m_freeTilingAct = nullptr;
    QAction* m_logAct = nullptr;
    QAction* m_preferencesAct = nullptr;
    QAction* m_appConfigAct = nullptr;
    QAction* m_newSessionFileAct = nullptr;
    QAction* m_openSessionFileAct = nullptr;
    QAction* m_saveSessionFileAsAct = nullptr;
    QAction* m_sessionSecurityAct = nullptr;
    QAction* m_navAct = nullptr;
    QAction* m_zoomInAct = nullptr;
    QAction* m_zoomOutAct = nullptr;
    QAction* m_zoomResetAct = nullptr;
    QAction* m_terminalFontAct = nullptr;

    QLabel* m_statusDot = nullptr;
    QLabel* m_statusSessionLabel = nullptr;
    QLabel* m_statusDimensionsLabel = nullptr;
    QLabel* m_statusLoggingLabel = nullptr;
    QString m_activeWorkspaceId;
    bool m_workspaceDirty = false;
};

} // namespace NiceTerm

#endif // NICETERM_MAINWINDOW_H
