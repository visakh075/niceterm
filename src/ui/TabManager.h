#ifndef NICETERM_TABMANAGER_H
#define NICETERM_TABMANAGER_H

#include <QTabWidget>
#include <QTabBar>
#include "TilingContainer.h"

namespace NiceTerm {

class TabManager : public QTabWidget {
    Q_OBJECT
public:
    explicit TabManager(QWidget* parent = nullptr);

    TilingContainer* createTab(const QString& title = "Session");
    TilingContainer* createTabWithSession(const SessionConfig& config);

    TilingContainer* activeContainer() const;
    TerminalPane* activePane() const;
    QToolButton* tabCloseButton(int index) const;

    void duplicateActivePane();
    void splitActivePane(Qt::Orientation orientation);
    void applyTilingToActiveTab(TilingMethod method);

signals:
    void activePaneChanged(TerminalPane* pane);

private slots:
    void onTabCloseRequested(int index);
    void onCurrentTabChanged(int index);

private:
    void setupUi();
};

} // namespace NiceTerm

#endif // NICETERM_TABMANAGER_H

