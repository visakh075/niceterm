#include "SessionNavigator.h"
#include "SessionDialog.h"
#include "SshConfigImportDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/ConfigManager.h"
#include "../backend/SshConfigParser.h"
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

namespace NiceTerm {

enum ItemType {
    ItemType_Folder = QTreeWidgetItem::UserType + 1,
    ItemType_Session = QTreeWidgetItem::UserType + 2
};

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
    connect(&ConfigManager::instance(), &ConfigManager::folderAdded, this, &SessionNavigator::refreshTree);
    connect(&ConfigManager::instance(), &ConfigManager::folderRemoved, this, &SessionNavigator::refreshTree);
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
    m_treeWidget = new QTreeWidget(this);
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

    layout->addWidget(m_treeWidget);
}

void SessionNavigator::refreshTree() {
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
                folderItem->setIcon(0, IconHelper::folderIcon());
                folderItem->setData(0, Qt::UserRole, currentPath);
                folderItem->setData(0, Qt::UserRole + 1, ItemType_Folder);
                folderItem->setExpanded(true);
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
        if (s.protocol == "Serial") {
            item->setToolTip(0, QString("%1\nPort: %2 (%3 baud)\nProtocol: %4")
                .arg(s.name, s.portName.isEmpty() ? "Default" : s.portName)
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
        if (visible && hasVisibleChild) {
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
            menu.addSeparator();
            menu.addAction(IconHelper::editIcon(), "Edit Configuration...", this, &SessionNavigator::onEditSelected);
            menu.addAction(IconHelper::duplicateIcon(), "Duplicate Configuration", this, &SessionNavigator::onDuplicateSelected);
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
            menu.addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
            menu.addSeparator();
            menu.addAction(IconHelper::trashIcon(), "Delete Folder", this, &SessionNavigator::onDeleteSelected);
        }
    } else {
        menu.addAction(IconHelper::plusIcon(), "New Session...", this, [this]() { onAddSessionTriggered(); });
        menu.addAction(IconHelper::folderIcon(), "New Folder...", this, [this]() { onAddFolderTriggered(); });
        menu.addSeparator();
        menu.addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
    }

    menu.exec(m_treeWidget->viewport()->mapToGlobal(pos));
}

void SessionNavigator::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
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
        ConfigManager::instance().addSession(dlg.sessionConfig());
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

    // Find and select the newly added folder
    std::function<QTreeWidgetItem*(QTreeWidgetItem*, const QString&)> findFolderItem =
        [&](QTreeWidgetItem* parent, const QString& path) -> QTreeWidgetItem* {
        int count = parent ? parent->childCount() : m_treeWidget->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            auto child = parent ? parent->child(i) : m_treeWidget->topLevelItem(i);
            if (child->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder &&
                child->data(0, Qt::UserRole).toString() == path) {
                return child;
            }
            auto found = findFolderItem(child, path);
            if (found) return found;
        }
        return nullptr;
    };

    auto item = findFolderItem(nullptr, fullPath);
    if (item) {
        m_treeWidget->setCurrentItem(item);
        m_treeWidget->scrollToItem(item);
    }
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

    auto sessions = dlg.selectedSessions();
    if (sessions.isEmpty()) {
        return;
    }

    QString folder = dlg.targetFolder();
    bool updateExisting = dlg.updateExisting();

    ConfigManager::instance().addFolder(folder);
    int count = 0;
    for (const auto& cfg : sessions) {
        if (updateExisting) {
            ConfigManager::instance().addOrUpdateSession(cfg);
        } else {
            ConfigManager::instance().addSession(cfg);
        }
        count++;
    }

    ConfigManager::instance().save();
    refreshTree();
    QMessageBox::information(this, "Import Complete",
                             QString("Successfully imported %1 host configurations into folder '%2'!").arg(count).arg(folder));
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

} // namespace NiceTerm
