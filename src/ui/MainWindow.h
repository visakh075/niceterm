#ifndef NICETERM_MAINWINDOW_H
#define NICETERM_MAINWINDOW_H

#include <QMainWindow>
#include <QDockWidget>
#include <QLabel>
#include <QToolButton>
#include "TabManager.h"
#include "SessionNavigator.h"

namespace NiceTerm {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

private slots:
    void onNewTabTriggered();
    void onDuplicatePaneTriggered();
    void onSplitVerticalTriggered();
    void onSplitHorizontalTriggered();
    void onSessionConnectRequested(const SessionConfig& config, ConnectMode mode);
    void onActivePaneChanged(TerminalPane* pane);
    void onAboutTriggered();

private:
    void setupUi();
    void setupMenuBar();
    void setupToolBar();
    void setupStatusBar();

    TabManager* m_tabManager = nullptr;
    SessionNavigator* m_navigator = nullptr;
    QDockWidget* m_navigatorDock = nullptr;
    QToolButton* m_layoutBtn = nullptr;

    QLabel* m_statusDot = nullptr;
    QLabel* m_statusSessionLabel = nullptr;
    QLabel* m_statusDimensionsLabel = nullptr;
    QLabel* m_statusLoggingLabel = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_MAINWINDOW_H
