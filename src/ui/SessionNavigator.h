#ifndef NICETERM_SESSIONNAVIGATOR_H
#define NICETERM_SESSIONNAVIGATOR_H

#include <QWidget>
#include <QTreeWidget>
#include <QLineEdit>
#include <QLabel>
#include <QToolButton>
#include <QAction>
#include "../core/SessionConfig.h"

namespace NiceTerm {

enum class ConnectMode {
    Default,
    NewTab,
    SplitVertical,
    SplitHorizontal
};

class SessionTreeWidget : public QTreeWidget {
    Q_OBJECT
public:
    explicit SessionTreeWidget(QWidget* parent = nullptr);

signals:
    void sessionDropped(const QString& sessionId, const QString& targetFolder,
                        const QString& anchorSessionId, bool insertBefore);
    void folderDropped(const QString& folderPath, const QString& targetFolder,
                       const QString& anchorFolderPath, bool insertBefore);

protected:
    void startDrag(Qt::DropActions supportedActions) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QTreeWidgetItem* m_draggedItem = nullptr;
};

class SessionNavigator : public QWidget {
    Q_OBJECT
public:
    explicit SessionNavigator(QWidget* parent = nullptr);

    void refreshTree();
    void applyTheme();

    void selectSession(const QString& sessionId);
    void selectFolder(const QString& folderPath);

public slots:
    void onImportSshConfigTriggered();

signals:
    void sessionConnectRequested(const SessionConfig& config, ConnectMode mode);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onFilterTextChanged(const QString& filter);
    void onItemDoubleClicked(QTreeWidgetItem* item, int column);
    void onItemExpanded(QTreeWidgetItem* item);
    void onItemCollapsed(QTreeWidgetItem* item);
    void onCustomContextMenuRequested(const QPoint& pos);
    void onItemChanged(QTreeWidgetItem* item, int column);

    void onAddSessionTriggered(const QString& targetFolder = QString());
    void onAddFolderTriggered(const QString& parentFolder = QString());
    void onRenameSelected();
    void onMoveSelected();
    void onMoveUpSelected();
    void onMoveDownSelected();
    void onEditSelected();
    void onDuplicateSelected();
    void onDeleteSelected();

    void onSessionDropped(const QString& sessionId, const QString& targetFolder,
                          const QString& anchorSessionId, bool insertBefore);
    void onFolderDropped(const QString& folderPath, const QString& targetFolder,
                         const QString& anchorFolderPath, bool insertBefore);

private:
    void setupUi();
    SessionConfig getSelectedSessionConfig() const;

    QToolButton* m_addBtn = nullptr;
    QToolButton* m_refreshBtn = nullptr;
    QAction* m_searchAction = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    SessionTreeWidget* m_treeWidget = nullptr;
    bool m_isRefreshing = false;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONNAVIGATOR_H
