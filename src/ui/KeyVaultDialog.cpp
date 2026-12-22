#include "KeyVaultDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/ConfigManager.h"
#include "../core/CryptoHelper.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QDir>
#include <QGuiApplication>
#include <QClipboard>
#include <QRadioButton>
#include <QProcess>
#include <QJsonDocument>

namespace NiceTerm {

KeyVaultDialog::KeyVaultDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Embedded SSH Key Vault");
    setSizeGripEnabled(true);
    setMinimumSize(520, 320);
    resize(780, 440);
    setupUi();
    reloadKeys();
}

void KeyVaultDialog::setupUi() {
    auto layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    m_securityBanner = new QLabel(this);
    m_securityBanner->setWordWrap(true);
    layout->addWidget(m_securityBanner);

    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels({"Name", "Type", "Protection", "Created"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setVisible(false);
    layout->addWidget(m_table, 1);

    auto btnRow = new QHBoxLayout();
    m_importBtn = new QPushButton(IconHelper::folderOpenIcon(), "Import...", this);
    m_pasteBtn = new QPushButton(IconHelper::plusIcon(), "Paste...", this);
    m_viewBtn = new QPushButton(IconHelper::eyeIcon(), "View...", this);
    m_passphraseBtn = new QPushButton(IconHelper::lockIcon(), "Passphrase...", this);
    m_exportBtn = new QPushButton(IconHelper::downloadIcon(), "Export...", this);
    m_renameBtn = new QPushButton(IconHelper::editIcon(), "Rename", this);
    m_deleteBtn = new QPushButton(IconHelper::trashIcon(), "Delete", this);
    auto closeBtn = new QPushButton(IconHelper::closeIcon(), "Close", this);

    connect(m_importBtn, &QPushButton::clicked, this, &KeyVaultDialog::onImportFileClicked);
    connect(m_pasteBtn, &QPushButton::clicked, this, &KeyVaultDialog::onPasteKeyClicked);
    connect(m_viewBtn, &QPushButton::clicked, this, &KeyVaultDialog::onViewClicked);
    connect(m_passphraseBtn, &QPushButton::clicked, this, &KeyVaultDialog::onPassphraseClicked);
    connect(m_exportBtn, &QPushButton::clicked, this, &KeyVaultDialog::onExportClicked);
    connect(m_renameBtn, &QPushButton::clicked, this, &KeyVaultDialog::onRenameClicked);
    connect(m_deleteBtn, &QPushButton::clicked, this, &KeyVaultDialog::onDeleteClicked);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::itemDoubleClicked, this, [this](QTableWidgetItem*) {
        onViewClicked();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        bool hasSel = !selectedKeyId().isEmpty();
        m_viewBtn->setEnabled(hasSel);
        m_passphraseBtn->setEnabled(hasSel);
        m_exportBtn->setEnabled(hasSel);
        m_renameBtn->setEnabled(hasSel);
        m_deleteBtn->setEnabled(hasSel);
    });

    btnRow->addWidget(m_importBtn);
    btnRow->addWidget(m_pasteBtn);
    btnRow->addWidget(m_viewBtn);
    btnRow->addWidget(m_passphraseBtn);
    btnRow->addWidget(m_exportBtn);
    btnRow->addWidget(m_renameBtn);
    btnRow->addWidget(m_deleteBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);
}

void KeyVaultDialog::reloadKeys() {
    bool locked = ConfigManager::instance().isFileLocked() && ConfigManager::instance().hasFilePassphrase();
    const auto& c = Theme::colors();
    if (locked) {
        m_securityBanner->setVisible(false);
    } else {
        m_securityBanner->setText(
            "Warning: Current session file is NOT encrypted. Embedded SSH private keys cannot be saved to unencrypted files. Please lock/encrypt the session file via File -> Session File Security / Password... first.");
        m_securityBanner->setStyleSheet(QString("padding: 8px 10px; border-radius: 5px; background-color: %1; color: %2; border: 1px solid %3;")
                                            .arg(c.bgSurface, c.statusYellow, c.statusYellow));
        m_securityBanner->setVisible(true);
    }
    m_importBtn->setEnabled(locked);
    m_pasteBtn->setEnabled(locked);

    m_table->setRowCount(0);
    const auto keys = ConfigManager::instance().embeddedKeys();
    for (const auto& k : keys) {
        int row = m_table->rowCount();
        m_table->insertRow(row);

        auto nameItem = new QTableWidgetItem(k.name);
        nameItem->setData(Qt::UserRole, k.id);
        m_table->setItem(row, 0, nameItem);
        m_table->setItem(row, 1, new QTableWidgetItem(k.keyType));
        QString prot = k.isDoubleEncrypted() ? "scrypt + AES-256-GCM" : "Session File AES-256-GCM";
        if (!k.keyPassphrase.isEmpty()) prot += " + Key Pass";
        m_table->setItem(row, 2, new QTableWidgetItem(prot));
        m_table->setItem(row, 3, new QTableWidgetItem(k.createdAt.left(10)));
    }

    bool hasSel = !selectedKeyId().isEmpty();
    m_viewBtn->setEnabled(hasSel);
    m_passphraseBtn->setEnabled(hasSel);
    m_exportBtn->setEnabled(hasSel);
    m_renameBtn->setEnabled(hasSel);
    m_deleteBtn->setEnabled(hasSel);
}

QString KeyVaultDialog::resolvePlainKey(const EmbeddedKeyConfig& key) const {
    if (!key.privateKey.isEmpty()) {
        return key.privateKey;
    }
    if (!key.encryptedPrivateKey.isEmpty()) {
        bool ok = false;
        QByteArray plain = CryptoHelper::decryptVaultSecret(
            key.encryptedPrivateKey, ConfigManager::instance().filePassphrase(), &ok);
        if (ok && !plain.isEmpty()) {
            QString res = QString::fromUtf8(plain);
            CryptoHelper::secureZero(plain);
            return res;
        }
        CryptoHelper::secureZero(plain);
    }
    return QString();
}

QString KeyVaultDialog::selectedKeyId() const {
    auto items = m_table->selectedItems();
    if (items.isEmpty()) return QString();
    int row = items.first()->row();
    auto item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

static bool saveEmbeddedKeyFromText(QWidget* parent, const QString& defaultName, QString keyText, QString* outKeyId = nullptr) {
    keyText = keyText.trimmed();
    if (keyText.isEmpty() || !keyText.contains("PRIVATE KEY")) {
        CryptoHelper::secureZero(keyText);
        QMessageBox::warning(parent, "Invalid Private Key",
                             "The provided text does not appear to be a valid SSH/PEM private key.");
        return false;
    }

    QDialog dlg(parent);
    dlg.setWindowTitle("Add Embedded SSH Key");
    auto form = new QFormLayout(&dlg);

    auto nameEdit = new QLineEdit(defaultName, &dlg);
    auto passEdit = new QLineEdit(&dlg);
    passEdit->setEchoMode(QLineEdit::Password);
    passEdit->setPlaceholderText("Optional OpenSSH key passphrase");
    form->addRow("Key Name:", nameEdit);
    form->addRow("Key Passphrase (if key is encrypted):", passEdit);

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() != QDialog::Accepted) {
        CryptoHelper::secureZero(keyText);
        return false;
    }

    QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) name = defaultName;

    EmbeddedKeyConfig key;
    key.name = name;
    key.keyType = EmbeddedKeyConfig::detectKeyType(keyText);
    key.keyPassphrase = passEdit->text();

    QString filePass = ConfigManager::instance().filePassphrase();
    if (!filePass.isEmpty()) {
        key.encryptedPrivateKey = CryptoHelper::encryptVaultSecret(keyText.toUtf8(), filePass);
    }
    if (key.encryptedPrivateKey.isEmpty()) {
        key.privateKey = keyText;
    }
    CryptoHelper::secureZero(keyText);

    if (outKeyId) *outKeyId = key.id;
    ConfigManager::instance().addOrUpdateEmbeddedKey(key);
    key.scrubSecrets();
    return true;
}

bool KeyVaultDialog::importKeyFromFile(QWidget* parent, const QString& filePath, QString* outKeyId) {
    bool locked = ConfigManager::instance().isFileLocked() && ConfigManager::instance().hasFilePassphrase();
    if (!locked) {
        QMessageBox::warning(parent, "Session File Not Encrypted",
                             "Embedded SSH private keys can only be saved in an encrypted session file.\n"
                             "Please lock/encrypt the session file via File -> Session File Security / Password... first.");
        return false;
    }

    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(parent, "Read Error", "Failed to open key file: " + filePath);
        return false;
    }
    QByteArray raw = f.readAll();
    f.close();
    QString text = QString::fromUtf8(raw);
    CryptoHelper::secureZero(raw);

    return saveEmbeddedKeyFromText(parent, QFileInfo(filePath).fileName(), std::move(text), outKeyId);
}

bool KeyVaultDialog::saveNewKeyFromText(const QString& defaultName, QString keyText) {
    if (!saveEmbeddedKeyFromText(this, defaultName, std::move(keyText))) {
        return false;
    }
    reloadKeys();
    return true;
}

void KeyVaultDialog::onImportFileClicked() {
    QString startDir = QDir::homePath() + "/.ssh";
    if (!QDir(startDir).exists()) startDir = QDir::homePath();

    QString filePath = QFileDialog::getOpenFileName(this, "Import SSH Private Key", startDir,
                                                    "All Files (*)");
    if (filePath.isEmpty()) return;

    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Read Error", "Failed to open key file: " + filePath);
        return;
    }
    QByteArray raw = f.readAll();
    f.close();
    QString text = QString::fromUtf8(raw);
    CryptoHelper::secureZero(raw);

    saveNewKeyFromText(QFileInfo(filePath).fileName(), std::move(text));
}

void KeyVaultDialog::onPasteKeyClicked() {
    QDialog dlg(this);
    dlg.setWindowTitle("Paste SSH Private Key");
    dlg.resize(520, 340);
    auto layout = new QVBoxLayout(&dlg);
    layout->addWidget(new QLabel("Paste your OpenSSH / PEM private key below:", &dlg));

    auto editor = new QPlainTextEdit(&dlg);
    editor->setPlaceholderText("-----BEGIN OPENSSH PRIVATE KEY-----\n...\n-----END OPENSSH PRIVATE KEY-----");
    layout->addWidget(editor, 1);

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() != QDialog::Accepted) return;
    QString text = editor->toPlainText();
    editor->clear();
    saveNewKeyFromText("Imported Key", std::move(text));
}

void KeyVaultDialog::onRenameClicked() {
    QString id = selectedKeyId();
    if (id.isEmpty()) return;
    EmbeddedKeyConfig key = ConfigManager::instance().getEmbeddedKey(id);
    if (!key.isValid()) return;

    bool ok = false;
    QString newName = QInputDialog::getText(this, "Rename Key", "Key Name:", QLineEdit::Normal, key.name, &ok).trimmed();
    if (!ok || newName.isEmpty()) return;

    key.name = newName;
    ConfigManager::instance().addOrUpdateEmbeddedKey(key);
    key.scrubSecrets();
    reloadKeys();
}

void KeyVaultDialog::onViewClicked() {
    QString id = selectedKeyId();
    if (id.isEmpty()) return;
    EmbeddedKeyConfig key = ConfigManager::instance().getEmbeddedKey(id);
    if (!key.isValid()) return;

    QString plainKey = resolvePlainKey(key);
    if (plainKey.isEmpty()) {
        key.scrubSecrets();
        QMessageBox::warning(this, "Unlock Error", "Unable to decrypt the selected key.");
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QString("View Key: %1 (%2)").arg(key.name, key.keyType));
    dlg.resize(620, 420);
    auto layout = new QVBoxLayout(&dlg);

    auto editor = new QPlainTextEdit(&dlg);
    editor->setReadOnly(true);
    editor->setPlainText(plainKey);
    QFont mono("monospace");
    mono.setStyleHint(QFont::Monospace);
    editor->setFont(mono);
    layout->addWidget(editor, 1);

    auto btnRow = new QHBoxLayout();
    auto copyBtn = new QPushButton(IconHelper::duplicateIcon(), "Copy to Clipboard", &dlg);
    auto closeBtn = new QPushButton(IconHelper::closeIcon(), "Close", &dlg);
    connect(copyBtn, &QPushButton::clicked, &dlg, [&plainKey]() {
        QGuiApplication::clipboard()->setText(plainKey);
    });
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(copyBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    dlg.exec();
    editor->clear();
    CryptoHelper::secureZero(plainKey);
    key.scrubSecrets();
}

void KeyVaultDialog::onPassphraseClicked() {
    QString id = selectedKeyId();
    if (id.isEmpty()) return;
    EmbeddedKeyConfig key = ConfigManager::instance().getEmbeddedKey(id);
    if (!key.isValid()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(QString("Key Passphrase: %1").arg(key.name));
    auto layout = new QVBoxLayout(&dlg);
    auto form = new QFormLayout();

    auto passEdit = new QLineEdit(key.keyPassphrase, &dlg);
    passEdit->setEchoMode(QLineEdit::Password);
    passEdit->setPlaceholderText("Leave empty to remove saved key passphrase");
    form->addRow("OpenSSH Key Passphrase:", passEdit);
    layout->addLayout(form);

    auto btnBox = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
    auto removeBtn = btnBox->addButton("Remove Passphrase", QDialogButtonBox::DestructiveRole);
    removeBtn->setIcon(IconHelper::trashIcon());
    connect(removeBtn, &QPushButton::clicked, &dlg, [&passEdit, &dlg]() {
        passEdit->clear();
        dlg.accept();
    });
    connect(btnBox, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(btnBox);

    if (dlg.exec() == QDialog::Accepted) {
        CryptoHelper::secureZero(key.keyPassphrase);
        key.keyPassphrase = passEdit->text();
        ConfigManager::instance().addOrUpdateEmbeddedKey(key);
        reloadKeys();
    }
    passEdit->clear();
    key.scrubSecrets();
}

void KeyVaultDialog::onExportClicked() {
    QString id = selectedKeyId();
    if (id.isEmpty()) return;
    EmbeddedKeyConfig key = ConfigManager::instance().getEmbeddedKey(id);
    if (!key.isValid()) return;

    QDialog optDlg(this);
    optDlg.setWindowTitle(QString("Export Key: %1").arg(key.name));
    auto optLayout = new QVBoxLayout(&optDlg);

    auto lockedRadio = new QRadioButton("Locked NiceTerm Key Backup (.ntkey — scrypt + AES-256-GCM)", &optDlg);
    auto sshRadio = new QRadioButton("Standard OpenSSH / PEM Key File (for ssh -i)", &optDlg);
    lockedRadio->setChecked(key.isDoubleEncrypted());
    sshRadio->setChecked(!key.isDoubleEncrypted());
    optLayout->addWidget(lockedRadio);
    optLayout->addWidget(sshRadio);

    auto passForm = new QFormLayout();
    auto exportPassEdit = new QLineEdit(&optDlg);
    exportPassEdit->setEchoMode(QLineEdit::Password);
    exportPassEdit->setPlaceholderText("Optional: lock exported OpenSSH key with passphrase");
    passForm->addRow("OpenSSH Export Passphrase:", exportPassEdit);
    optLayout->addLayout(passForm);
    exportPassEdit->setEnabled(sshRadio->isChecked());
    connect(sshRadio, &QRadioButton::toggled, exportPassEdit, &QLineEdit::setEnabled);

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &optDlg);
    connect(buttons, &QDialogButtonBox::accepted, &optDlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &optDlg, &QDialog::reject);
    optLayout->addWidget(buttons);

    if (optDlg.exec() != QDialog::Accepted) {
        key.scrubSecrets();
        return;
    }

    if (lockedRadio->isChecked()) {
        QString defaultPath = QDir::homePath() + "/" + key.name + ".ntkey";
        QString outPath = QFileDialog::getSaveFileName(this, "Export Locked Key Backup", defaultPath,
                                                       "NiceTerm Key Backup (*.ntkey);;All Files (*)");
        if (!outPath.isEmpty()) {
            EmbeddedKeyConfig exportObj = key;
            exportObj.scrubSecrets(); // Never write plaintext privateKey or keyPassphrase to backup
            QByteArray jsonBytes = QJsonDocument(exportObj.toJson()).toJson(QJsonDocument::Indented);
            QFile f(outPath);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                f.write(jsonBytes);
                f.flush();
                f.close();
                QFile::setPermissions(outPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                QMessageBox::information(this, "Export Complete", "Locked key backup exported to:\n" + outPath);
            } else {
                QMessageBox::warning(this, "Export Failed", "Could not write to:\n" + outPath);
            }
        }
        key.scrubSecrets();
        return;
    }

    QString plainKey = resolvePlainKey(key);
    if (plainKey.isEmpty()) {
        key.scrubSecrets();
        QMessageBox::warning(this, "Unlock Error", "Unable to decrypt the selected key for export.");
        return;
    }

    QString defaultPath = QDir::homePath() + "/" + key.name;
    QString outPath = QFileDialog::getSaveFileName(this, "Export SSH Private Key", defaultPath, "All Files (*)");
    if (!outPath.isEmpty()) {
        QByteArray bytes = plainKey.toUtf8();
        if (!bytes.endsWith('\n')) bytes.append('\n');

        QFile f(outPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            f.write(bytes);
            f.flush();
            f.close();
            QFile::setPermissions(outPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

            QString newPass = exportPassEdit->text();
            if (!newPass.isEmpty()) {
                QProcess proc;
                proc.start("ssh-keygen", {"-p", "-P", key.keyPassphrase, "-N", newPass, "-f", outPath});
                proc.waitForFinished(5000);
                CryptoHelper::secureZero(newPass);
            }
            QMessageBox::information(this, "Export Complete", "Key exported to:\n" + outPath);
        } else {
            QMessageBox::warning(this, "Export Failed", "Could not write to:\n" + outPath);
        }
        CryptoHelper::secureZero(bytes);
    }

    exportPassEdit->clear();
    CryptoHelper::secureZero(plainKey);
    key.scrubSecrets();
}

void KeyVaultDialog::onDeleteClicked() {
    QString id = selectedKeyId();
    if (id.isEmpty()) return;
    EmbeddedKeyConfig key = ConfigManager::instance().getEmbeddedKey(id);
    if (!key.isValid()) return;

    auto btn = QMessageBox::question(this, "Delete Embedded Key",
                                     QString("Delete embedded key '%1'? Any sessions referencing it will no longer authenticate with this key.")
                                         .arg(key.name));
    key.scrubSecrets();
    if (btn != QMessageBox::Yes) return;

    ConfigManager::instance().removeEmbeddedKey(id);
    reloadKeys();
}

} // namespace NiceTerm
