#include "SessionNavigator.h"
#include "MainWindow.h"
#include "SessionDialog.h"
#include "SftpBrowserDialog.h"
#include "SshConfigImportDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/ConfigManager.h"
#include "../backend/SshConfigParser.h"
#include "../backend/SerialDeviceResolver.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolButton>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QKeyEvent>
#include <QLabel>
#include <QAction>
#include <QFileDialog>
#include <QStyle>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDrag>
#include <QTimer>
#include <QSet>

namespace NiceTerm {

enum ItemType {
    ItemType_Folder = QTreeWidgetItem::UserType + 1,
    ItemType_Session = QTreeWidgetItem::UserType + 2
};

// ============================================================================
// SessionTreeWidget Implementation
// ============================================================================

SessionTreeWidget::SessionTreeWidget(QWidget* parent)
    : QTreeWidget(parent)
{
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setEditTriggers(QAbstractItemView::EditKeyPressed);
}

void SessionTreeWidget::startDrag(Qt::DropActions supportedActions) {
    Q_UNUSED(supportedActions);
    auto items = selectedItems();
    if (items.isEmpty()) {
        auto item = currentItem();
        if (item) items.append(item);
    }
    if (items.isEmpty()) return;

    m_draggedItem = items.first();
    auto drag = new QDrag(this);
    drag->setMimeData(model()->mimeData(selectedIndexes()));
    drag->setPixmap(m_draggedItem->icon(0).pixmap(16, 16));

    drag->exec(Qt::CopyAction);
    m_draggedItem = nullptr;
}

void SessionTreeWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->source() == this) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void SessionTreeWidget::dragMoveEvent(QDragMoveEvent* event) {
    if (event->source() != this) {
        event->ignore();
        return;
    }

    auto draggedItem = m_draggedItem ? m_draggedItem : currentItem();
    if (!draggedItem) {
        event->ignore();
        return;
    }

    auto targetItem = itemAt(event->pos());
    int draggedType = draggedItem->data(0, Qt::UserRole + 1).toInt();

    if (draggedType == ItemType_Folder && targetItem) {
        int targetType = targetItem->data(0, Qt::UserRole + 1).toInt();
        QString draggedPath = draggedItem->data(0, Qt::UserRole).toString();

        QString targetPath;
        if (targetType == ItemType_Folder) {
            targetPath = targetItem->data(0, Qt::UserRole).toString();
        } else if (targetItem->parent()) {
            targetPath = targetItem->parent()->data(0, Qt::UserRole).toString();
        }

        // Prevent dropping a folder into itself or its own subfolder
        if (targetPath == draggedPath || targetPath.startsWith(draggedPath + "/")) {
            event->ignore();
            return;
        }
    }

    QTreeWidget::dragMoveEvent(event);
    event->acceptProposedAction();
}

void SessionTreeWidget::dropEvent(QDropEvent* event) {
    if (event->source() != this) {
        event->ignore();
        return;
    }

    auto draggedItem = m_draggedItem ? m_draggedItem : currentItem();
    if (!draggedItem) {
        event->ignore();
        return;
    }

    int draggedType = draggedItem->data(0, Qt::UserRole + 1).toInt();
    QString draggedIdOrPath = draggedItem->data(0, Qt::UserRole).toString();

    auto targetItem = itemAt(event->pos());
    QString targetFolder;
    QString anchorIdOrPath;
    bool insertBefore = false;

    if (targetItem) {
        int targetType = targetItem->data(0, Qt::UserRole + 1).toInt();
        auto indicator = dropIndicatorPosition();

        if (draggedType == ItemType_Session) {
            if (targetType == ItemType_Folder) {
                if (indicator == QAbstractItemView::OnItem) {
                    targetFolder = targetItem->data(0, Qt::UserRole).toString();
                } else {
                    targetFolder = targetItem->parent() ? targetItem->parent()->data(0, Qt::UserRole).toString() : "";
                    insertBefore = true;
                }
            } else {
                targetFolder = targetItem->parent() ? targetItem->parent()->data(0, Qt::UserRole).toString() : "";
                anchorIdOrPath = targetItem->data(0, Qt::UserRole).toString();
                insertBefore = (indicator == QAbstractItemView::AboveItem);
            }
        } else if (draggedType == ItemType_Folder) {
            if (targetType == ItemType_Folder) {
                if (indicator == QAbstractItemView::OnItem) {
                    targetFolder = targetItem->data(0, Qt::UserRole).toString();
                } else {
                    targetFolder = targetItem->parent() ? targetItem->parent()->data(0, Qt::UserRole).toString() : "";
                    anchorIdOrPath = targetItem->data(0, Qt::UserRole).toString();
                    insertBefore = (indicator == QAbstractItemView::AboveItem);
                }
            } else {
                targetFolder = targetItem->parent() ? targetItem->parent()->data(0, Qt::UserRole).toString() : "";
            }
        }
    }

    event->accept();

    // Defer signal emission so Qt completely finishes the drag event loop
    // before ConfigManager updates and rebuilds the tree
    QTimer::singleShot(0, this, [this, draggedType, draggedIdOrPath, targetFolder, anchorIdOrPath, insertBefore]() {
        if (draggedType == ItemType_Session) {
            emit sessionDropped(draggedIdOrPath, targetFolder, anchorIdOrPath, insertBefore);
        } else if (draggedType == ItemType_Folder) {
            emit folderDropped(draggedIdOrPath, targetFolder, anchorIdOrPath, insertBefore);
        }
    });
}

// ============================================================================
// SessionNavigator Implementation
// ============================================================================

SessionNavigator::SessionNavigator(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("sessionNavigator");

    setupUi();
    refreshTree();

    connect(&ConfigManager::instance(), &ConfigManager::configLoaded, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::sessionAdded, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::sessionUpdated, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::sessionRemoved, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::sessionsReordered, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::folderAdded, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::folderRemoved, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::folderRenamed, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::foldersReordered, this, &SessionNavigator::refreshTree);
}

void SessionNavigator::setupUi() {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    // Search Box with search icon
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter sessions...");
    m_filterEdit->setClearButtonEnabled(true);
    m_searchAction = m_filterEdit->addAction(IconHelper::searchIcon(), QLineEdit::LeadingPosition);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &SessionNavigator::onFilterTextChanged);

    // Small '+' icon button with popup menu
    m_addBtn = new QToolButton(this);
    m_addBtn->setObjectName("navigatorAddButton");
    m_addBtn->setIcon(IconHelper::plusIcon());
    m_addBtn->setIconSize(QSize(14, 14));
    m_addBtn->setFixedSize(24, 24);
    m_addBtn->setToolTip("Add Session or Folder...");
    m_addBtn->setPopupMode(QToolButton::InstantPopup);
    m_addBtn->setAutoRaise(true);

    auto addMenu = new QMenu(m_addBtn);
    auto addSessionAct = addMenu->addAction(IconHelper::sshIcon(), "New Session...", this, [this]() {
        onAddSessionTriggered();
    });
    auto addFolderAct = addMenu->addAction(IconHelper::folderIcon(), "New Folder...", this, [this]() {
        onAddFolderTriggered();
    });
    addMenu->addSeparator();
    auto importAct = addMenu->addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
    m_addBtn->setMenu(addMenu);

    // Refresh icon button
    m_refreshBtn = new QToolButton(this);
    m_refreshBtn->setObjectName("navigatorRefreshButton");
    m_refreshBtn->setIcon(IconHelper::refreshIcon());
    m_refreshBtn->setIconSize(QSize(14, 14));
    m_refreshBtn->setFixedSize(24, 24);
    m_refreshBtn->setToolTip("Refresh List");
    m_refreshBtn->setAutoRaise(true);
    connect(m_refreshBtn, &QToolButton::clicked, this, &SessionNavigator::refreshTree);

    // Sleek single-line toolbar with filter input and action buttons
    auto toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(4);
    toolbarLayout->addWidget(m_filterEdit, 1);
    toolbarLayout->addWidget(m_addBtn);
    toolbarLayout->addWidget(m_refreshBtn);
    layout->addLayout(toolbarLayout);

    // Tree Widget
    m_treeWidget = new SessionTreeWidget(this);
    m_treeWidget->setHeaderHidden(true);
    m_treeWidget->setIndentation(14);
    m_treeWidget->setIconSize(QSize(16, 16));
    m_treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    QPalette pal = m_treeWidget->palette();
    pal.setColor(QPalette::Highlight, Qt::transparent);
    m_treeWidget->setPalette(pal);

    connect(m_treeWidget, &QTreeWidget::itemDoubleClicked, this, &SessionNavigator::onItemDoubleClicked);
    connect(m_treeWidget, &QTreeWidget::itemExpanded, this, &SessionNavigator::onItemExpanded);
    connect(m_treeWidget, &QTreeWidget::itemCollapsed, this, &SessionNavigator::onItemCollapsed);
    connect(m_treeWidget, &QTreeWidget::customContextMenuRequested, this, &SessionNavigator::onCustomContextMenuRequested);
    connect(m_treeWidget, &QTreeWidget::itemChanged, this, &SessionNavigator::onItemChanged);
    connect(m_treeWidget, &SessionTreeWidget::sessionDropped, this, &SessionNavigator::onSessionDropped);
    connect(m_treeWidget, &SessionTreeWidget::folderDropped, this, &SessionNavigator::onFolderDropped);

    auto moveUpAct = new QAction(this);
    moveUpAct->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    moveUpAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(moveUpAct, &QAction::triggered, this, &SessionNavigator::onMoveUpSelected);
    addAction(moveUpAct);

    auto moveDownAct = new QAction(this);
    moveDownAct->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Down));
    moveDownAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(moveDownAct, &QAction::triggered, this, &SessionNavigator::onMoveDownSelected);
    addAction(moveDownAct);

    layout->addWidget(m_treeWidget);
}

void SessionNavigator::refreshTree() {
    // Collect expanded folders before clearing
    QSet<QString> expandedFolders;
    bool hasPreviousItems = (m_treeWidget->topLevelItemCount() > 0);
    std::function<void(QTreeWidgetItem*)> saveExpanded = [&](QTreeWidgetItem* item) {
        if (!item) return;
        if (item->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder && item->isExpanded()) {
            expandedFolders.insert(item->data(0, Qt::UserRole).toString());
        }
        for (int i = 0; i < item->childCount(); ++i) {
            saveExpanded(item->child(i));
        }
    };
    for (int i = 0; i < m_treeWidget->topLevelItemCount(); ++i) {
        saveExpanded(m_treeWidget->topLevelItem(i));
    }

    // Collect current selection
    QString prevSelectedSessionId;
    QString prevSelectedFolderPath;
    auto cur = m_treeWidget->currentItem();
    if (cur) {
        int t = cur->data(0, Qt::UserRole + 1).toInt();
        if (t == ItemType_Session) {
            prevSelectedSessionId = cur->data(0, Qt::UserRole).toString();
        } else if (t == ItemType_Folder) {
            prevSelectedFolderPath = cur->data(0, Qt::UserRole).toString();
        }
    }

    m_isRefreshing = true;
    m_treeWidget->clear();
    auto& cm = ConfigManager::instance();

    QMap<QString, QTreeWidgetItem*> folderItems;

    // Create folders
    for (const auto& folderPath : cm.folders()) {
        QStringList parts = folderPath.split('/', Qt::SkipEmptyParts);
        QString currentPath;
        QTreeWidgetItem* parentItem = nullptr;

        for (const auto& part : parts) {
            currentPath = currentPath.isEmpty() ? part : (currentPath + "/" + part);
            if (!folderItems.contains(currentPath)) {
                auto folderItem = new QTreeWidgetItem(parentItem ? parentItem : m_treeWidget->invisibleRootItem());
                folderItem->setText(0, part);
                folderItem->setData(0, Qt::UserRole, currentPath);
                folderItem->setData(0, Qt::UserRole + 1, ItemType_Folder);
                folderItem->setFlags(folderItem->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
                bool isExp = (!hasPreviousItems || expandedFolders.contains(currentPath));
                folderItem->setExpanded(isExp);
                folderItem->setIcon(0, isExp ? IconHelper::folderOpenIcon() : IconHelper::folderIcon());
                folderItems[currentPath] = folderItem;
            }
            parentItem = folderItems[currentPath];
        }
    }

    // Add sessions
    for (const auto& s : cm.sessions()) {
        QTreeWidgetItem* parentItem = m_treeWidget->invisibleRootItem();
        if (!s.folder.isEmpty() && folderItems.contains(s.folder)) {
            parentItem = folderItems[s.folder];
        }

        auto item = new QTreeWidgetItem(parentItem);
        item->setText(0, s.name);
        item->setFlags(item->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled);
        if (s.protocol == "Serial") {
            QString devInfo = s.serialDescription;
            QString cleanLoc = SerialDeviceResolver::cleanUsbLocation(s.serialUsbPath);
            if (!cleanLoc.isEmpty()) {
                devInfo += QString(" [USB Port: %1]").arg(cleanLoc);
            }
            if (!s.serialSerialNumber.isEmpty()) {
                devInfo += QString(" (S/N: %1)").arg(s.serialSerialNumber);
            }
            if (!devInfo.isEmpty()) {
                devInfo = "\nDevice: " + devInfo;
            }
            QString matchModeInfo = s.serialRequireExactMatch ? "\nMatch: Exact Required" : "";
            item->setToolTip(0, QString("%1%2%3\nPort: %4 (%5 baud)\nProtocol: %6")
                .arg(s.name, devInfo, matchModeInfo)
                .arg(s.portName.isEmpty() ? "Auto-Detect" : s.portName)
                .arg(s.baudRate)
                .arg(s.protocol));
        } else if (s.protocol == "Local") {
            item->setToolTip(0, QString("%1\nShell: %2\nProtocol: Local Terminal")
                .arg(s.name, s.localShell.isEmpty() ? "Default" : s.localShell));
        } else {
            item->setToolTip(0, QString("%1\nHost: %2:%3\nProtocol: %4").arg(s.name, s.host).arg(s.port).arg(s.protocol));
        }
        item->setData(0, Qt::UserRole, s.id);
        item->setData(0, Qt::UserRole + 1, ItemType_Session);

        if (s.protocol == "SSH") {
            item->setIcon(0, IconHelper::sshIcon());
        } else if (s.protocol == "Serial") {
            item->setIcon(0, IconHelper::serialIcon());
        } else if (s.protocol == "Local") {
            item->setIcon(0, IconHelper::localIcon());
        } else {
            item->setIcon(0, IconHelper::mockIcon());
        }
    }

    onFilterTextChanged(m_filterEdit->text());

    if (!prevSelectedSessionId.isEmpty()) {
        selectSession(prevSelectedSessionId);
    } else if (!prevSelectedFolderPath.isEmpty()) {
        selectFolder(prevSelectedFolderPath);
    }

    m_isRefreshing = false;
}

void SessionNavigator::applyTheme() {
    if (m_addBtn) {
        m_addBtn->setIcon(IconHelper::plusIcon());
    }
    if (m_refreshBtn) {
        m_refreshBtn->setIcon(IconHelper::refreshIcon());
    }
    if (m_searchAction) {
        m_searchAction->setIcon(IconHelper::searchIcon());
    }
    refreshTree();
    style()->unpolish(this);
    style()->polish(this);
    if (m_treeWidget) {
        m_treeWidget->style()->unpolish(m_treeWidget);
        m_treeWidget->style()->polish(m_treeWidget);
    }
}

void SessionNavigator::onItemExpanded(QTreeWidgetItem* item) {
    if (item && item->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder) {
        item->setIcon(0, IconHelper::folderOpenIcon());
    }
}

void SessionNavigator::onItemCollapsed(QTreeWidgetItem* item) {
    if (item && item->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder) {
        item->setIcon(0, IconHelper::folderIcon());
    }
}

void SessionNavigator::onFilterTextChanged(const QString& filter) {
    QString q = filter.trimmed().toLower();
    auto& cm = ConfigManager::instance();

    std::function<bool(QTreeWidgetItem*)> filterItem = [&](QTreeWidgetItem* item) -> bool {
        bool match = false;
        int type = item->data(0, Qt::UserRole + 1).toInt();

        if (type == ItemType_Session) {
            QString id = item->data(0, Qt::UserRole).toString();
            SessionConfig cfg = cm.getSession(id);
            if (q.isEmpty() ||
                cfg.name.toLower().contains(q) ||
                cfg.host.toLower().contains(q) ||
                cfg.portName.toLower().contains(q) ||
                cfg.localShell.toLower().contains(q) ||
                cfg.protocol.toLower().contains(q)) {
                match = true;
            }
        } else if (type == ItemType_Folder) {
            if (q.isEmpty() || item->text(0).toLower().contains(q)) {
                match = true;
            }
        }

        bool hasVisibleChild = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (filterItem(item->child(i))) {
                hasVisibleChild = true;
            }
        }

        bool visible = match || hasVisibleChild;
        item->setHidden(!visible);
        if (!q.isEmpty() && visible && hasVisibleChild) {
            item->setExpanded(true);
        }
        return visible;
    };

    for (int i = 0; i < m_treeWidget->topLevelItemCount(); ++i) {
        filterItem(m_treeWidget->topLevelItem(i));
    }
}

void SessionNavigator::onItemDoubleClicked(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column);
    if (!item) return;

    int type = item->data(0, Qt::UserRole + 1).toInt();
    if (type == ItemType_Session) {
        QString id = item->data(0, Qt::UserRole).toString();
        SessionConfig cfg = ConfigManager::instance().getSession(id);
        emit sessionConnectRequested(cfg, ConnectMode::Default);
    }
}

void SessionNavigator::onCustomContextMenuRequested(const QPoint& pos) {
    auto item = m_treeWidget->itemAt(pos);
    QMenu menu(this);

    if (item) {
        m_treeWidget->setCurrentItem(item);
        int type = item->data(0, Qt::UserRole + 1).toInt();
        if (type == ItemType_Session) {
            QString id = item->data(0, Qt::UserRole).toString();
            SessionConfig cfg = ConfigManager::instance().getSession(id);

            auto connectAct = menu.addAction(IconHelper::sshIcon(), "Connect", this, [this, cfg]() {
                emit sessionConnectRequested(cfg, ConnectMode::Default);
            });
            QFont boldFont = connectAct->font();
            boldFont.setBold(true);
            connectAct->setFont(boldFont);

            menu.addAction(IconHelper::newTabIcon(), "Connect in New Tab", this, [this, cfg]() {
                emit sessionConnectRequested(cfg, ConnectMode::NewTab);
            });
            menu.addAction(IconHelper::splitVerticalIcon(), "Connect in Split (Right)", this, [this, cfg]() {
                emit sessionConnectRequested(cfg, ConnectMode::SplitVertical);
            });
            menu.addAction(IconHelper::splitHorizontalIcon(), "Connect in Split (Down)", this, [this, cfg]() {
                emit sessionConnectRequested(cfg, ConnectMode::SplitHorizontal);
            });
            if (cfg.isRemoteSshOrSftp()) {
                menu.addAction(IconHelper::sftpIcon(), "Open SFTP File Browser...", this, [this, cfg]() {
                    auto mainWin = qobject_cast<MainWindow*>(window());
                    if (mainWin) {
                        mainWin->openSftpSession(cfg);
                    } else {
                        auto dialog = new SftpBrowserDialog(cfg, this);
                        dialog->show();
                        dialog->raise();
                        dialog->activateWindow();
                    }
                });
            }
            menu.addSeparator();
            menu.addAction(IconHelper::editIcon(), "Edit Configuration...", this, &SessionNavigator::onEditSelected);
            menu.addAction(IconHelper::duplicateIcon(), "Duplicate Configuration", this, &SessionNavigator::onDuplicateSelected);
            menu.addAction("Rename...\tF2", this, &SessionNavigator::onRenameSelected);
            menu.addAction("Move to Folder...", this, &SessionNavigator::onMoveSelected);

            const auto folderSessions = ConfigManager::instance().sessionsInFolder(cfg.folder);
            int posInFolder = -1;
            for (int i = 0; i < folderSessions.size(); ++i) {
                if (folderSessions[i].id == cfg.id) {
                    posInFolder = i;
                    break;
                }
            }
            auto moveUpAct = menu.addAction("Move Up\tAlt+Up", this, &SessionNavigator::onMoveUpSelected);
            moveUpAct->setEnabled(posInFolder > 0);
            auto moveDownAct = menu.addAction("Move Down\tAlt+Down", this, &SessionNavigator::onMoveDownSelected);
            moveDownAct->setEnabled(posInFolder >= 0 && posInFolder + 1 < folderSessions.size());

            menu.addSeparator();
            menu.addAction(IconHelper::trashIcon(), "Delete Session", this, &SessionNavigator::onDeleteSelected);
        } else if (type == ItemType_Folder) {
            QString folderPath = item->data(0, Qt::UserRole).toString();
            menu.addAction(IconHelper::plusIcon(), "New Session in Folder...", this, [this, folderPath]() {
                onAddSessionTriggered(folderPath);
            });
            menu.addAction(IconHelper::folderIcon(), "New Subfolder...", this, [this, folderPath]() {
                onAddFolderTriggered(folderPath);
            });
            menu.addSeparator();
            menu.addAction("Rename...\tF2", this, &SessionNavigator::onRenameSelected);
            menu.addAction("Move to Folder...", this, &SessionNavigator::onMoveSelected);

            const QStringList siblings = ConfigManager::instance().siblingFolders(folderPath);
            int posInParent = siblings.indexOf(folderPath);
            auto moveUpAct = menu.addAction("Move Up\tAlt+Up", this, &SessionNavigator::onMoveUpSelected);
            moveUpAct->setEnabled(posInParent > 0);
            auto moveDownAct = menu.addAction("Move Down\tAlt+Down", this, &SessionNavigator::onMoveDownSelected);
            moveDownAct->setEnabled(posInParent >= 0 && posInParent + 1 < siblings.size());

            menu.addSeparator();
            menu.addAction("Expand All", m_treeWidget, &QTreeWidget::expandAll);
            menu.addAction("Collapse All", m_treeWidget, &QTreeWidget::collapseAll);
            menu.addSeparator();
            menu.addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
            menu.addSeparator();
            menu.addAction(IconHelper::trashIcon(), "Delete Folder", this, &SessionNavigator::onDeleteSelected);
        }
    } else {
        menu.addAction(IconHelper::plusIcon(), "New Session...", this, [this]() { onAddSessionTriggered(); });
        menu.addAction(IconHelper::folderIcon(), "New Folder...", this, [this]() { onAddFolderTriggered(); });
        menu.addSeparator();
        menu.addAction("Expand All", m_treeWidget, &QTreeWidget::expandAll);
        menu.addAction("Collapse All", m_treeWidget, &QTreeWidget::collapseAll);
        menu.addSeparator();
        menu.addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
    }

    menu.exec(m_treeWidget->viewport()->mapToGlobal(pos));
}

void SessionNavigator::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_F2) {
        onRenameSelected();
        return;
    } else if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        onDeleteSelected();
        return;
    } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        auto item = m_treeWidget->currentItem();
        if (item) {
            onItemDoubleClicked(item, 0);
        }
        return;
    }
    QWidget::keyPressEvent(event);
}

void SessionNavigator::onAddSessionTriggered(const QString& targetFolder) {
    SessionConfig cfg;
    cfg.name = "New Host";
    cfg.folder = targetFolder;

    if (cfg.folder.isEmpty()) {
        auto item = m_treeWidget->currentItem();
        if (item && item->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder) {
            cfg.folder = item->data(0, Qt::UserRole).toString();
        }
    }

    SessionDialog dlg(cfg, this);
    if (dlg.exec() == QDialog::Accepted) {
        auto newCfg = dlg.sessionConfig();
        ConfigManager::instance().addSession(newCfg);
        selectSession(newCfg.id);
    }
}

void SessionNavigator::onAddFolderTriggered(const QString& parentFolder) {
    bool ok = false;
    QString promptTitle = parentFolder.isEmpty() ? "New Folder" : QString("New Subfolder in '%1'").arg(parentFolder);
    QString name = QInputDialog::getText(this, promptTitle, "Folder Name:", QLineEdit::Normal, "", &ok);
    if (!ok) return;

    QString cleanName = name.trimmed();
    while (cleanName.startsWith('/')) cleanName.remove(0, 1);
    while (cleanName.endsWith('/')) cleanName.chop(1);
    if (cleanName.isEmpty()) return;

    QString fullPath = parentFolder.isEmpty() ? cleanName : (parentFolder + "/" + cleanName);
    if (ConfigManager::instance().folders().contains(fullPath)) {
        QMessageBox::information(this, "Folder Exists", QString("Folder '%1' already exists.").arg(cleanName));
        return;
    }

    ConfigManager::instance().addFolder(fullPath);
    selectFolder(fullPath);
}

void SessionNavigator::onImportSshConfigTriggered() {
    QString defaultPath = SshConfigParser::defaultSshConfigPath();
    QString targetPath = defaultPath;

    if (!QFile::exists(defaultPath)) {
        targetPath = QFileDialog::getOpenFileName(this, "Select OpenSSH Config File", QDir::homePath(),
                                                 "SSH Config (*config* *.*);;All Files (*)");
        if (targetPath.isEmpty()) {
            return;
        }
    } else {
        auto reply = QMessageBox::question(this, "Import OpenSSH Config",
                                           QString("Import hosts from default OpenSSH configuration at:\n%1\n\nClick Yes to import, or No to choose another file.").arg(defaultPath),
                                           QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (reply == QMessageBox::Cancel) {
            return;
        } else if (reply == QMessageBox::No) {
            targetPath = QFileDialog::getOpenFileName(this, "Select OpenSSH Config File", QDir::homePath(),
                                                     "SSH Config (*config* *.*);;All Files (*)");
            if (targetPath.isEmpty()) {
                return;
            }
        }
    }

    SshConfigImportDialog dlg(targetPath, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    int count = SshConfigImportDialog::applyImport(dlg, this);
    if (count <= 0) {
        return;
    }

    refreshTree();
    QMessageBox::information(this, "Import Complete",
                             QString("Successfully imported %1 host configurations into folder '%2'!").arg(count).arg(dlg.targetFolder()));
}

void SessionNavigator::onEditSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item || item->data(0, Qt::UserRole + 1).toInt() != ItemType_Session) return;

    QString id = item->data(0, Qt::UserRole).toString();
    SessionConfig cfg = ConfigManager::instance().getSession(id);
    SessionDialog dlg(cfg, this);
    if (dlg.exec() == QDialog::Accepted) {
        ConfigManager::instance().updateSession(dlg.sessionConfig());
    }
}

void SessionNavigator::onDuplicateSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item || item->data(0, Qt::UserRole + 1).toInt() != ItemType_Session) return;

    QString id = item->data(0, Qt::UserRole).toString();
    SessionConfig cfg = ConfigManager::instance().getSession(id);
    cfg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    cfg.name = cfg.name + " (Copy)";
    ConfigManager::instance().addSession(cfg);
}

void SessionNavigator::onDeleteSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item) return;

    int type = item->data(0, Qt::UserRole + 1).toInt();
    if (type == ItemType_Session) {
        QString id = item->data(0, Qt::UserRole).toString();
        auto reply = QMessageBox::question(this, "Delete Session",
                                           "Are you sure you want to delete this session configuration?",
                                           QMessageBox::Yes | QMessageBox::No);
        if (reply == QMessageBox::Yes) {
            ConfigManager::instance().removeSession(id);
        }
    } else if (type == ItemType_Folder) {
        QString folder = item->data(0, Qt::UserRole).toString();
        auto reply = QMessageBox::question(this, "Delete Folder",
                                           QString("Delete folder '%1'?\nSessions inside will be moved to root.").arg(folder),
                                           QMessageBox::Yes | QMessageBox::No);
        if (reply == QMessageBox::Yes) {
            ConfigManager::instance().removeFolder(folder);
        }
    }
}

void SessionNavigator::onRenameSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item) return;
    m_treeWidget->editItem(item, 0);
}

void SessionNavigator::onItemChanged(QTreeWidgetItem* item, int column) {
    if (m_isRefreshing || !item || column != 0) return;

    int type = item->data(0, Qt::UserRole + 1).toInt();
    QString newText = item->text(0).trimmed();
    QString idOrPath = item->data(0, Qt::UserRole).toString();

    // Defer the model update to the next event loop iteration so Qt's inline editor
    // completes its commitData and closeEditor cleanly before the tree is refreshed.
    QTimer::singleShot(0, this, [this, type, newText, idOrPath]() {
        auto& cm = ConfigManager::instance();

        if (type == ItemType_Session) {
            SessionConfig cfg = cm.getSession(idOrPath);
            if (cfg.id.isEmpty()) return;

            if (newText.isEmpty()) {
                refreshTree();
                return;
            }

            if (newText != cfg.name) {
                cm.renameSession(idOrPath, newText);
                selectSession(idOrPath);
            }
        } else if (type == ItemType_Folder) {
            QString lastPart = idOrPath.split('/', Qt::SkipEmptyParts).last();

            if (newText.isEmpty() || newText.contains('/') || newText.contains('\\')) {
                if (newText.contains('/') || newText.contains('\\')) {
                    QMessageBox::warning(this, "Invalid Folder Name", "Folder name cannot contain '/' or '\\'.");
                }
                refreshTree();
                return;
            }

            if (newText == lastPart) {
                return;
            }

            QString parentPath;
            int lastSlash = idOrPath.lastIndexOf('/');
            if (lastSlash != -1) {
                parentPath = idOrPath.left(lastSlash);
            }
            QString newPath = parentPath.isEmpty() ? newText : (parentPath + "/" + newText);

            if (cm.folders().contains(newPath)) {
                QMessageBox::warning(this, "Folder Exists", QString("A folder named '%1' already exists here.").arg(newText));
                refreshTree();
                return;
            }

            if (cm.renameFolder(idOrPath, newPath)) {
                selectFolder(newPath);
            }
        }
    });
}

void SessionNavigator::onMoveSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item) return;

    auto& cm = ConfigManager::instance();
    int type = item->data(0, Qt::UserRole + 1).toInt();

    QStringList folderChoices;
    folderChoices << "[Root Level]";

    if (type == ItemType_Session) {
        QString sessionId = item->data(0, Qt::UserRole).toString();
        SessionConfig cfg = cm.getSession(sessionId);
        for (const auto& f : cm.folders()) {
            folderChoices << f;
        }
        int currentIndex = 0;
        if (!cfg.folder.isEmpty()) {
            int idx = folderChoices.indexOf(cfg.folder);
            if (idx != -1) currentIndex = idx;
        }

        bool ok = false;
        QString chosen = QInputDialog::getItem(this, "Move Session",
                                              QString("Move '%1' to folder:").arg(cfg.name),
                                              folderChoices, currentIndex, false, &ok);
        if (!ok) return;

        QString targetFolder = (chosen == "[Root Level]") ? "" : chosen;
        if (targetFolder != cfg.folder) {
            if (cm.moveSession(sessionId, targetFolder)) {
                selectSession(sessionId);
            }
        }
    } else if (type == ItemType_Folder) {
        QString folderPath = item->data(0, Qt::UserRole).toString();
        for (const auto& f : cm.folders()) {
            if (f == folderPath || f.startsWith(folderPath + "/")) {
                continue;
            }
            folderChoices << f;
        }

        QString parentPath;
        int lastSlash = folderPath.lastIndexOf('/');
        if (lastSlash != -1) {
            parentPath = folderPath.left(lastSlash);
        }

        int currentIndex = 0;
        if (!parentPath.isEmpty()) {
            int idx = folderChoices.indexOf(parentPath);
            if (idx != -1) currentIndex = idx;
        }

        bool ok = false;
        QString chosen = QInputDialog::getItem(this, "Move Folder",
                                              QString("Move folder '%1' into:").arg(folderPath),
                                              folderChoices, currentIndex, false, &ok);
        if (!ok) return;

        QString targetParent = (chosen == "[Root Level]") ? "" : chosen;
        if (targetParent == parentPath) return;

        QString folderName = folderPath.split('/', Qt::SkipEmptyParts).last();
        QString newPath = targetParent.isEmpty() ? folderName : (targetParent + "/" + folderName);

        if (cm.folders().contains(newPath)) {
            QMessageBox::warning(this, "Folder Exists", QString("Folder '%1' already exists in target destination.").arg(newPath));
            return;
        }

        if (cm.renameFolder(folderPath, newPath)) {
            selectFolder(newPath);
        }
    }
}

void SessionNavigator::onMoveUpSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item) return;

    auto& cm = ConfigManager::instance();
    int type = item->data(0, Qt::UserRole + 1).toInt();
    QString idOrPath = item->data(0, Qt::UserRole).toString();

    if (type == ItemType_Session) {
        if (cm.moveSessionStep(idOrPath, -1)) {
            selectSession(idOrPath);
        }
    } else if (type == ItemType_Folder) {
        if (cm.moveFolderStep(idOrPath, -1)) {
            selectFolder(idOrPath);
        }
    }
}

void SessionNavigator::onMoveDownSelected() {
    auto item = m_treeWidget->currentItem();
    if (!item) return;

    auto& cm = ConfigManager::instance();
    int type = item->data(0, Qt::UserRole + 1).toInt();
    QString idOrPath = item->data(0, Qt::UserRole).toString();

    if (type == ItemType_Session) {
        if (cm.moveSessionStep(idOrPath, 1)) {
            selectSession(idOrPath);
        }
    } else if (type == ItemType_Folder) {
        if (cm.moveFolderStep(idOrPath, 1)) {
            selectFolder(idOrPath);
        }
    }
}

void SessionNavigator::onSessionDropped(const QString& sessionId, const QString& targetFolder,
                                        const QString& anchorSessionId, bool insertBefore) {
    auto& cm = ConfigManager::instance();
    if (cm.moveSessionTo(sessionId, targetFolder, anchorSessionId, insertBefore)) {
        selectSession(sessionId);
    }
}

void SessionNavigator::onFolderDropped(const QString& folderPath, const QString& targetFolder,
                                       const QString& anchorFolderPath, bool insertBefore) {
    auto& cm = ConfigManager::instance();
    if (folderPath.isEmpty() || folderPath == targetFolder || targetFolder.startsWith(folderPath + "/")) {
        return;
    }

    QString parentPath;
    int lastSlash = folderPath.lastIndexOf('/');
    if (lastSlash != -1) {
        parentPath = folderPath.left(lastSlash);
    }

    QString folderName = folderPath.split('/', Qt::SkipEmptyParts).last();
    QString newPath = targetFolder.isEmpty() ? folderName : (targetFolder + "/" + folderName);

    if (parentPath != targetFolder && cm.folders().contains(newPath)) {
        QMessageBox::warning(this, "Folder Exists", QString("Folder '%1' already exists in target destination.").arg(newPath));
        return;
    }

    if (cm.moveFolderTo(folderPath, targetFolder, anchorFolderPath, insertBefore)) {
        selectFolder(newPath);
    }
}

void SessionNavigator::selectSession(const QString& sessionId) {
    if (sessionId.isEmpty() || !m_treeWidget) return;

    std::function<QTreeWidgetItem*(QTreeWidgetItem*)> findSession = [&](QTreeWidgetItem* parent) -> QTreeWidgetItem* {
        int count = parent ? parent->childCount() : m_treeWidget->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            auto child = parent ? parent->child(i) : m_treeWidget->topLevelItem(i);
            if (child->data(0, Qt::UserRole + 1).toInt() == ItemType_Session &&
                child->data(0, Qt::UserRole).toString() == sessionId) {
                return child;
            }
            auto found = findSession(child);
            if (found) return found;
        }
        return nullptr;
    };

    auto item = findSession(nullptr);
    if (item) {
        auto p = item->parent();
        while (p) {
            p->setExpanded(true);
            p = p->parent();
        }
        m_treeWidget->setCurrentItem(item);
        m_treeWidget->scrollToItem(item);
    }
}

void SessionNavigator::selectFolder(const QString& folderPath) {
    if (folderPath.isEmpty() || !m_treeWidget) return;

    std::function<QTreeWidgetItem*(QTreeWidgetItem*)> findFolder = [&](QTreeWidgetItem* parent) -> QTreeWidgetItem* {
        int count = parent ? parent->childCount() : m_treeWidget->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            auto child = parent ? parent->child(i) : m_treeWidget->topLevelItem(i);
            if (child->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder &&
                child->data(0, Qt::UserRole).toString() == folderPath) {
                return child;
            }
            auto found = findFolder(child);
            if (found) return found;
        }
        return nullptr;
    };

    auto item = findFolder(nullptr);
    if (item) {
        auto p = item->parent();
        while (p) {
            p->setExpanded(true);
            p = p->parent();
        }
        item->setExpanded(true);
        m_treeWidget->setCurrentItem(item);
        m_treeWidget->scrollToItem(item);
    }
}

} // namespace NiceTerm
