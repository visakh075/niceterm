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

namespace NiceTerm {

enum ItemType {
    ItemType_Folder = QTreeWidgetItem::UserType + 1,
    ItemType_Session = QTreeWidgetItem::UserType + 2
};

SessionNavigator::SessionNavigator(QWidget* parent)
    : QWidget(parent)
{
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

    // Sleek header bar
    auto headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(2, 0, 2, 0);
    headerLayout->setSpacing(4);

    auto titleLabel = new QLabel("SESSIONS", this);
    titleLabel->setStyleSheet(Theme::navigatorTitleStyle());
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();

    // Small '+' icon button with popup menu
    auto addBtn = new QToolButton(this);
    addBtn->setIcon(IconHelper::plusIcon(QColor(180, 180, 180)));
    addBtn->setToolTip("Add Session or Folder...");
    addBtn->setPopupMode(QToolButton::InstantPopup);
    addBtn->setAutoRaise(true);

    auto addMenu = new QMenu(addBtn);
    auto addSessionAct = addMenu->addAction(IconHelper::sshIcon(), "New Session...", this, [this]() {
        onAddSessionTriggered();
    });
    auto addFolderAct = addMenu->addAction(IconHelper::folderIcon(), "New Folder...", this, [this]() {
        onAddFolderTriggered();
    });
    addMenu->addSeparator();
    auto importAct = addMenu->addAction(IconHelper::sshIcon(), "Import from ~/.ssh/config...", this, &SessionNavigator::onImportSshConfigTriggered);
    addBtn->setMenu(addMenu);
    headerLayout->addWidget(addBtn);

    // Refresh icon button
    auto refreshBtn = new QToolButton(this);
    refreshBtn->setIcon(IconHelper::refreshIcon(QColor(180, 180, 180)));
    refreshBtn->setToolTip("Refresh List");
    refreshBtn->setAutoRaise(true);
    connect(refreshBtn, &QToolButton::clicked, this, &SessionNavigator::refreshTree);
    headerLayout->addWidget(refreshBtn);

    layout->addLayout(headerLayout);

    // Search Box with search icon
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter sessions...");
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->addAction(IconHelper::searchIcon(QColor(130, 130, 130)), QLineEdit::LeadingPosition);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &SessionNavigator::onFilterTextChanged);
    layout->addWidget(m_filterEdit);

    // Tree Widget
    m_treeWidget = new QTreeWidget(this);
    m_treeWidget->setHeaderHidden(true);
    m_treeWidget->setIndentation(14);
    m_treeWidget->setIconSize(QSize(16, 16));
    m_treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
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
        item->setToolTip(0, QString("%1\nHost: %2:%3\nProtocol: %4").arg(s.name, s.host).arg(s.port).arg(s.protocol));
        item->setData(0, Qt::UserRole, s.id);
        item->setData(0, Qt::UserRole + 1, ItemType_Session);

        if (s.protocol == "SSH") {
            item->setIcon(0, IconHelper::sshIcon());
        } else if (s.protocol == "Serial") {
            item->setIcon(0, IconHelper::serialIcon());
        } else {
            item->setIcon(0, IconHelper::mockIcon());
        }
    }

    onFilterTextChanged(m_filterEdit->text());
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
                cfg.protocol.toLower().contains(q)) {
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
    QString parent = parentFolder;
    if (parent.isEmpty()) {
        auto item = m_treeWidget->currentItem();
        if (item && item->data(0, Qt::UserRole + 1).toInt() == ItemType_Folder) {
            parent = item->data(0, Qt::UserRole).toString();
        }
    }

    QString name = QInputDialog::getText(this, "New Folder", "Folder Name:", QLineEdit::Normal, "", &ok);
    if (ok && !name.trimmed().isEmpty()) {
        QString fullPath = parent.isEmpty() ? name.trimmed() : (parent + "/" + name.trimmed());
        ConfigManager::instance().addFolder(fullPath);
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
