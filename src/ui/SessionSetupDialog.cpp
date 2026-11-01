#include "SessionSetupDialog.h"
#include "SessionUnlockDialog.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../core/AppConfig.h"
#include "../core/ConfigManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>

namespace NiceTerm {

SessionSetupDialog::SessionSetupDialog(const QString& missingPath, QWidget* parent)
    : QDialog(parent), m_missingPath(missingPath)
{
    setWindowTitle("NiceTerm — Session File Setup");
    setModal(true);
    setMinimumWidth(500);
    setupUi();
}

void SessionSetupDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(16);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    // Header layout
    auto headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(12);

    auto iconLabel = new QLabel(this);
    iconLabel->setPixmap(IconHelper::sshIcon().pixmap(32, 32));
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto headerTextLayout = new QVBoxLayout();
    auto titleLabel = new QLabel("Session Configuration Setup", this);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 2);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);

    QString desc;
    if (!m_missingPath.isEmpty()) {
        desc = QString("No session configuration file was found at:\n%1\n\nChoose an option below to get started:").arg(m_missingPath);
    } else {
        desc = "Choose how you would like to set up your NiceTerm session configuration:";
    }
    auto descLabel = new QLabel(desc, this);
    descLabel->setWordWrap(true);
    descLabel->setStyleSheet(Theme::statusBarMutedStyle());

    headerTextLayout->addWidget(titleLabel);
    headerTextLayout->addWidget(descLabel);
    headerLayout->addLayout(headerTextLayout, 1);
    mainLayout->addLayout(headerLayout);

    // Option 1: Open Existing File
    auto openGroup = new QGroupBox("Option 1: Open an Existing Session File", this);
    auto openLayout = new QVBoxLayout(openGroup);
    auto openBtn = new QPushButton("Browse & Open Existing Session File...", openGroup);
    openBtn->setIcon(IconHelper::folderIcon());
    openBtn->setStyleSheet(QString("padding: 8px 16px; font-weight: bold;"));
    connect(openBtn, &QPushButton::clicked, this, &SessionSetupDialog::onOpenExistingClicked);
    openLayout->addWidget(openBtn);
    mainLayout->addWidget(openGroup);

    // Option 2: Create New File
    auto createGroup = new QGroupBox("Option 2: Create a New Session File", this);
    auto createLayout = new QVBoxLayout(createGroup);

    auto pathForm = new QFormLayout();
    auto pathRowLayout = new QHBoxLayout();
    QString defaultPath = AppConfig::defaultSessionsPath();
    m_createPathEdit = new QLineEdit(defaultPath, createGroup);
    auto browseBtn = new QPushButton("Browse...", createGroup);
    connect(browseBtn, &QPushButton::clicked, this, &SessionSetupDialog::onBrowseCreatePath);
    pathRowLayout->addWidget(m_createPathEdit, 1);
    pathRowLayout->addWidget(browseBtn);
    pathForm->addRow("Save Location:", pathRowLayout);
    createLayout->addLayout(pathForm);

    m_lockCheckBox = new QCheckBox("Protect session file with a master password (Lock file)", createGroup);
    m_lockCheckBox->setChecked(false);
    connect(m_lockCheckBox, &QCheckBox::toggled, this, &SessionSetupDialog::onLockCheckboxToggled);
    createLayout->addWidget(m_lockCheckBox);

    auto passForm = new QFormLayout();
    m_passwordEdit = new QLineEdit(createGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText("Enter password to lock session file");
    m_passwordEdit->setEnabled(false);

    m_confirmPasswordEdit = new QLineEdit(createGroup);
    m_confirmPasswordEdit->setEchoMode(QLineEdit::Password);
    m_confirmPasswordEdit->setPlaceholderText("Confirm password");
    m_confirmPasswordEdit->setEnabled(false);

    passForm->addRow("Password:", m_passwordEdit);
    passForm->addRow("Confirm:", m_confirmPasswordEdit);
    createLayout->addLayout(passForm);

    m_createBtn = new QPushButton("Create & Open Session File", createGroup);
    m_createBtn->setIcon(IconHelper::plusIcon());
    m_createBtn->setStyleSheet(QString("background-color: %1; color: white; font-weight: bold; padding: 8px 16px;")
        .arg(Theme::colors().accentBlueDark));
    connect(m_createBtn, &QPushButton::clicked, this, &SessionSetupDialog::onCreateClicked);
    createLayout->addWidget(m_createBtn);

    mainLayout->addWidget(createGroup);

    // Error label
    m_errorLabel = new QLabel(this);
    m_errorLabel->setStyleSheet("color: #ef4444; font-weight: bold; font-size: 11px;");
    m_errorLabel->hide();
    mainLayout->addWidget(m_errorLabel);

    // Cancel Button
    auto cancelLayout = new QHBoxLayout();
    cancelLayout->addStretch(1);
    auto cancelBtn = new QPushButton("Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    cancelLayout->addWidget(cancelBtn);
    mainLayout->addLayout(cancelLayout);
}

void SessionSetupDialog::onLockCheckboxToggled(bool checked) {
    m_passwordEdit->setEnabled(checked);
    m_confirmPasswordEdit->setEnabled(checked);
    if (checked) {
        m_passwordEdit->setFocus();
    } else {
        m_passwordEdit->clear();
        m_confirmPasswordEdit->clear();
        m_errorLabel->hide();
    }
}

void SessionSetupDialog::onBrowseCreatePath() {
    QString path = QFileDialog::getSaveFileName(this, "Select Location for Session File",
                                               m_createPathEdit->text(),
                                               "JSON Files (*.json)");
    if (!path.isEmpty()) {
        if (!path.endsWith(".json", Qt::CaseInsensitive)) {
            path += ".json";
        }
        m_createPathEdit->setText(path);
    }
}

void SessionSetupDialog::onOpenExistingClicked() {
    m_errorLabel->hide();
    QString file = QFileDialog::getOpenFileName(this, "Open Existing Session File",
                                               QDir::homePath(),
                                               "JSON Files (*.json);;All Files (*)");
    if (file.isEmpty()) return;

    if (ConfigManager::instance().isFileEncrypted(file)) {
        SessionUnlockDialog unlockDlg(file, this);
        if (unlockDlg.exec() == QDialog::Accepted) {
            m_selectedPath = file;
            m_passphrase = unlockDlg.enteredPassphrase();
            m_wasCreated = false;
            accept();
        } else if (unlockDlg.actionResult() == SessionUnlockDialog::OpenAnother) {
            onOpenExistingClicked();
        }
    } else {
        // Unencrypted file
        m_selectedPath = file;
        m_passphrase.clear();
        m_wasCreated = false;
        accept();
    }
}

void SessionSetupDialog::onCreateClicked() {
    m_errorLabel->hide();
    QString path = m_createPathEdit->text().trimmed();
    if (path.isEmpty()) {
        m_errorLabel->setText("Please specify a valid file path.");
        m_errorLabel->show();
        return;
    }

    QString pass;
    if (m_lockCheckBox->isChecked()) {
        pass = m_passwordEdit->text();
        QString confirm = m_confirmPasswordEdit->text();
        if (pass.isEmpty()) {
            m_errorLabel->setText("Password cannot be empty when file protection is enabled.");
            m_errorLabel->show();
            m_passwordEdit->setFocus();
            return;
        }
        if (pass != confirm) {
            m_errorLabel->setText("Passwords do not match.");
            m_errorLabel->show();
            m_confirmPasswordEdit->selectAll();
            m_confirmPasswordEdit->setFocus();
            return;
        }
    }

    bool created = ConfigManager::instance().createNewSessionFile(path, pass);
    if (!created) {
        m_errorLabel->setText("Failed to create file at the specified path. Check permissions.");
        m_errorLabel->show();
        return;
    }

    m_selectedPath = path;
    m_passphrase = pass;
    m_wasCreated = true;
    accept();
}

} // namespace NiceTerm
