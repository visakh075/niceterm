#ifndef NICETERM_SESSIONNAVIGATOR_H
#define NICETERM_SESSIONNAVIGATOR_H

#include <QWidget>
#include <QTreeWidget>
#include <QLineEdit>
#include "../core/SessionConfig.h"

namespace NiceTerm {

enum class ConnectMode {
    Default,
    NewTab,
    SplitVertical,
    SplitHorizontal
};

class SessionNavigator : public QWidget {
    Q_OBJECT
public:
    explicit SessionNavigator(QWidget* parent = nullptr);

    void refreshTree();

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

    void onAddSessionTriggered(const QString& targetFolder = QString());
    void onAddFolderTriggered(const QString& parentFolder = QString());
    void onEditSelected();
    void onDuplicateSelected();
    void onDeleteSelected();

private:
    void setupUi();
    SessionConfig getSelectedSessionConfig() const;

    QLineEdit* m_filterEdit = nullptr;
    QTreeWidget* m_treeWidget = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONNAVIGATOR_H
