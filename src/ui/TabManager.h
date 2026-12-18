#ifndef NICETERM_TABMANAGER_H
#define NICETERM_TABMANAGER_H

#include <QTabWidget>
#include <QTabBar>
#include "TilingContainer.h"

namespace NiceTerm {

class WelcomeWidget;
class SftpBrowserWidget;
class AppLogWidget;

class TabManager : public QTabWidget {
    Q_OBJECT
public:
    explicit TabManager(QWidget* parent = nullptr);
    ~TabManager() override { disconnect(); }

    WelcomeWidget* showWelcomeTab();
    bool isWelcomeTabActive() const;
    WelcomeWidget* welcomeWidget() const;
    AppLogWidget* showAppLogTab();

    TilingContainer* createTab(const QString& title = "Session");
    TilingContainer* createTabWithSession(const SessionConfig& config);
    SftpBrowserWidget* openSftpTab(const SessionConfig& config);

    TilingContainer* activeContainer() const;
    TerminalPane* activePane() const;
    QToolButton* tabCloseButton(int index) const;

    void duplicateActivePane();
    void splitActivePane(Qt::Orientation orientation);
    void applyTilingToActiveTab(TilingMethod method);
    void applyTheme();

    void clubTabs(int sourceTabIndex, int targetTabIndex, DropZone zone = DropZone::Center);
    TilingContainer* detachPaneToNewTab(TerminalPane* pane, int targetIndex = -1);
    void updateTabHeader(int index);
    void renameTab(int index, const QString& newTitle);
    void promptRenameTab(int index);

    WorkspaceConfig exportWorkspace(const QString& name = QString()) const;
    void restoreWorkspace(const WorkspaceConfig& workspace);

    bool isCurrentTabLoggingActive() const;
    void toggleCurrentTabLogging();
    void startCurrentTabLogging(const QString& baseFolder = QString());
    void stopCurrentTabLogging();

    void handleDrop(QDropEvent* event) { dropEvent(event); }

signals:
    void activePaneChanged(TerminalPane* pane);
    void loggingStateChanged();
    void textCopied(const QString& summary);
    void newSessionDialogRequested();
    void openSftpRequested(const SessionConfig& config = SessionConfig());
    void importSshConfigRequested();
    void openWorkspaceRequested(const QString& workspaceId);
    void workspaceModified();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onTabCloseRequested(int index);
    void onCurrentTabChanged(int index);
    void onPaneDropOnTabRequested(TerminalPane* pane, int targetTabIndex);
    void onPaneDropOnNewTabRequested(TerminalPane* pane);

private:
    void setupUi();
    void markWorkspaceModified();
    QToolButton* m_newTabBtn = nullptr;
    bool m_restoringWorkspace = false;
};

} // namespace NiceTerm

#endif // NICETERM_TABMANAGER_H

