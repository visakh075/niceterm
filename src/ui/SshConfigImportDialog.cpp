#include "SshConfigImportDialog.h"
#include "KeyVaultDialog.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../core/ConfigManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QMap>

namespace NiceTerm {

SshConfigImportDialog::SshConfigImportDialog(const QString& configFilePath, QWidget* parent)
    : QDialog(parent), m_configFilePath(configFilePath)
{
    setWindowTitle("Import OpenSSH Configurations");
    setSizeGripEnabled(true);
    setMinimumSize(540, 360);
    resize(760, 500);

    m_entries = SshConfigParser::parseFile(m_configFilePath);
    setupUi();
    populateTable();
}

void SshConfigImportDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Header with file info
    QFileInfo fi(m_configFilePath);
    m_headerLabel = new QLabel(
        QString("Found <b>%1</b> host definitions in <code>%2</code>.<br>"
                "Select which configurations to import and choose a target folder:")
            .arg(m_entries.size()).arg(fi.fileName()), this);
    mainLayout->addWidget(m_headerLabel);

    // Table of Hosts
    m_table = new QTableWidget(this);
    m_table->setColumnCount(7);
    m_table->setHorizontalHeaderLabels({
        "", "Host Alias", "Destination", "User", "Key File", "Proxy", "Forwards"
    });
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);
    mainLayout->addWidget(m_table);

    // Controls below table
    auto selectActionLayout = new QHBoxLayout();
    auto selectAllBtn = new QPushButton(IconHelper::checkIcon(), "Select All", this);
    connect(selectAllBtn, &QPushButton::clicked, this, [this]() { selectAll(true); });
    auto deselectAllBtn = new QPushButton(IconHelper::closeIcon(), "Deselect All", this);
    connect(deselectAllBtn, &QPushButton::clicked, this, [this]() { selectAll(false); });

    m_statusLabel = new QLabel(this);
    m_statusLabel->setStyleSheet("color: #a1a1aa; font-size: 11px;");

    selectActionLayout->addWidget(selectAllBtn);
    selectActionLayout->addWidget(deselectAllBtn);
    selectActionLayout->addSpacing(16);
    selectActionLayout->addWidget(m_statusLabel);
    selectActionLayout->addStretch();
    mainLayout->addLayout(selectActionLayout);

    // Target Folder & Overwrite
    auto folderLayout = new QHBoxLayout();
    auto folderLabel = new QLabel("Import into Folder:", this);
    m_folderCombo = new QComboBox(this);
    m_folderCombo->setEditable(true);
    m_folderCombo->addItem("SSH Config");

    auto existingFolders = ConfigManager::instance().folders();
    for (const auto& f : existingFolders) {
        if (f != "SSH Config" && m_folderCombo->findText(f) < 0) {
            m_folderCombo->addItem(f);
        }
    }
    m_folderCombo->setCurrentText("SSH Config");
    folderLayout->addWidget(folderLabel);
    folderLayout->addWidget(m_folderCombo, 1);
    mainLayout->addLayout(folderLayout);

    m_updateExistingCheck = new QCheckBox("Update existing sessions with matching names (preserve saved passwords)", this);
    m_updateExistingCheck->setChecked(true);
    mainLayout->addWidget(m_updateExistingCheck);

    bool vaultAvailable = ConfigManager::instance().isFileLocked() && ConfigManager::instance().hasFilePassphrase();
    m_importKeysToVaultCheck = new QCheckBox("Import referenced private keys into Embedded Key Vault", this);
    m_importKeysToVaultCheck->setChecked(false);
    m_importKeysToVaultCheck->setEnabled(vaultAvailable);
    if (!vaultAvailable) {
        m_importKeysToVaultCheck->setToolTip("Encrypt/lock the session file first (File -> Session File Security / Password...) to store keys in the Embedded Key Vault.");
    }
    mainLayout->addWidget(m_importKeysToVaultCheck);

    // Dialog Button Box
    auto btnBox = new QDialogButtonBox(this);
    m_importBtn = btnBox->addButton("Import Selected", QDialogButtonBox::AcceptRole);
    m_importBtn->setIcon(IconHelper::sshIcon(QColor("#ffffff")));
    m_importBtn->setStyleSheet(Theme::authDialogOkButtonStyle());

    auto cancelBtn = btnBox->addButton(QDialogButtonBox::Cancel);
    cancelBtn->setIcon(IconHelper::closeIcon());
    connect(btnBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(btnBox);
}

void SshConfigImportDialog::populateTable() {
    m_table->setRowCount(m_entries.size());

    for (int row = 0; row < m_entries.size(); ++row) {
        const auto& entry = m_entries[row];

        // 0: Checkbox
        auto checkItem = new QTableWidgetItem();
        checkItem->setCheckState(Qt::Checked);
        m_table->setItem(row, 0, checkItem);

        // 1: Host Alias
        auto aliasItem = new QTableWidgetItem(entry.hostPattern);
        aliasItem->setFont(QFont("", -1, QFont::Bold));
        aliasItem->setFlags(aliasItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 1, aliasItem);

        // 2: Destination
        QString dest = entry.hostName.isEmpty() ? entry.hostPattern : entry.hostName;
        if (entry.port > 0 && entry.port != 22) {
            dest += QString(":%1").arg(entry.port);
        }
        auto destItem = new QTableWidgetItem(dest);
        destItem->setFlags(destItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 2, destItem);

        // 3: User
        auto userItem = new QTableWidgetItem(entry.user.isEmpty() ? "-" : entry.user);
        userItem->setFlags(userItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 3, userItem);

        // 4: Key File
        QString keyDisplay = entry.identityFile.isEmpty() ? "(interactive / password)" : QFileInfo(entry.identityFile).fileName();
        auto keyItem = new QTableWidgetItem(keyDisplay);
        keyItem->setToolTip(entry.identityFile);
        keyItem->setFlags(keyItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 4, keyItem);

        // 5: Proxy
        QString proxyStr = "None";
        if (!entry.proxyJump.isEmpty()) {
            proxyStr = "Jump: " + entry.proxyJump;
        } else if (!entry.proxyCommand.isEmpty()) {
            proxyStr = "Command: " + entry.proxyCommand;
        }
        auto proxyItem = new QTableWidgetItem(proxyStr);
        proxyItem->setToolTip(proxyStr);
        proxyItem->setFlags(proxyItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 5, proxyItem);

        // 6: Forwards
        QStringList fwds;
        if (!entry.dynamicForward.isEmpty()) {
            fwds << QString("D:%1").arg(entry.dynamicForward);
        }
        for (const auto& lf : entry.localForwards) {
            fwds << QString("L:%1").arg(lf);
        }
        for (const auto& rf : entry.remoteForwards) {
            fwds << QString("R:%1").arg(rf);
        }
        auto fwdItem = new QTableWidgetItem(fwds.isEmpty() ? "-" : fwds.join(", "));
        fwdItem->setToolTip(fwds.join("\n"));
        fwdItem->setFlags(fwdItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 6, fwdItem);
    }

    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item && item->column() == 0) {
            updateSelectedCount();
        }
    });

    updateSelectedCount();
}

void SshConfigImportDialog::selectAll(bool select) {
    m_table->blockSignals(true);
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto item = m_table->item(row, 0);
        if (item) {
            item->setCheckState(select ? Qt::Checked : Qt::Unchecked);
        }
    }
    m_table->blockSignals(false);
    updateSelectedCount();
}

void SshConfigImportDialog::updateSelectedCount() {
    int selected = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto item = m_table->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            selected++;
        }
    }
    m_statusLabel->setText(QString("%1 of %2 hosts selected").arg(selected).arg(m_entries.size()));
    m_importBtn->setText(QString("Import %1 Selected").arg(selected));
    m_importBtn->setEnabled(selected > 0);
}

QString SshConfigImportDialog::targetFolder() const {
    return m_folderCombo ? m_folderCombo->currentText().trimmed() : "SSH Config";
}

bool SshConfigImportDialog::updateExisting() const {
    return m_updateExistingCheck ? m_updateExistingCheck->isChecked() : true;
}

bool SshConfigImportDialog::importKeysToVault() const {
    return m_importKeysToVaultCheck && m_importKeysToVaultCheck->isEnabled() && m_importKeysToVaultCheck->isChecked();
}

int SshConfigImportDialog::applyImport(const SshConfigImportDialog& dlg, QWidget* parent) {
    auto sessions = dlg.selectedSessions();
    if (sessions.isEmpty()) return 0;

    QString folder = dlg.targetFolder();
    bool updateExisting = dlg.updateExisting();
    bool importToVault = dlg.importKeysToVault();

    QMap<QString, QString> importedKeyMap;
    if (importToVault) {
        for (auto& cfg : sessions) {
            if (cfg.keyPath.isEmpty()) continue;
            if (!importedKeyMap.contains(cfg.keyPath)) {
                if (QFileInfo::exists(cfg.keyPath)) {
                    QString newKeyId;
                    if (KeyVaultDialog::importKeyFromFile(parent, cfg.keyPath, &newKeyId) && !newKeyId.isEmpty()) {
                        importedKeyMap.insert(cfg.keyPath, newKeyId);
                    } else {
                        importedKeyMap.insert(cfg.keyPath, QString());
                    }
                } else {
                    importedKeyMap.insert(cfg.keyPath, QString());
                }
            }
            const QString mappedId = importedKeyMap.value(cfg.keyPath);
            if (!mappedId.isEmpty()) {
                cfg.embeddedKeyId = mappedId;
            }
        }
    }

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
    return count;
}

QList<SessionConfig> SshConfigImportDialog::selectedSessions() const {
    QList<SessionConfig> result;
    QString folder = targetFolder();
    if (folder.isEmpty()) {
        folder = "SSH Config";
    }

    for (int row = 0; row < m_table->rowCount() && row < m_entries.size(); ++row) {
        auto item = m_table->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            SessionConfig cfg = SshConfigParser::entryToSessionConfig(m_entries[row], folder);
            if (m_configFilePath != SshConfigParser::defaultSshConfigPath()) {
                cfg.customConfigFile = m_configFilePath;
            }
            result.append(cfg);
        }
    }
    return result;
}

} // namespace NiceTerm

