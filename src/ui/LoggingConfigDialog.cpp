#include "LoggingConfigDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/AppConfig.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QDateTime>
#include <QMessageBox>

namespace NiceTerm {

LoggingConfigDialog::LoggingConfigDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Logging & Application Configurations");
    setWindowIcon(IconHelper::settingsIcon());
    resize(580, 520);

    setupUi();
    loadValues();
}

void LoggingConfigDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(14);

    const auto& c = Theme::colors();
    QString helpStyle = QString("color: %1; font-size: 11px;").arg(c.textMuted);

    // 1. Log Storage Group
    auto storageGroup = new QGroupBox("Default Log Directory", this);
    auto storageLayout = new QHBoxLayout(storageGroup);

    m_logDirEdit = new QLineEdit(this);
    m_logDirEdit->setPlaceholderText("~/.niceterm/logs");
    storageLayout->addWidget(m_logDirEdit, 1);

    m_browseDirBtn = new QToolButton(this);
    m_browseDirBtn->setIcon(IconHelper::folderOpenIcon());
    m_browseDirBtn->setToolTip("Browse Folder...");
    connect(m_browseDirBtn, &QToolButton::clicked, this, &LoggingConfigDialog::onBrowseDirectory);
    storageLayout->addWidget(m_browseDirBtn);

    m_openDirBtn = new QToolButton(this);
    m_openDirBtn->setIcon(IconHelper::moreIcon());
    m_openDirBtn->setToolTip("Open Folder in File Manager");
    connect(m_openDirBtn, &QToolButton::clicked, this, &LoggingConfigDialog::onOpenDirectory);
    storageLayout->addWidget(m_openDirBtn);

    mainLayout->addWidget(storageGroup);

    // 2. Log Format & Rules Group
    auto formatGroup = new QGroupBox("Log Mode & File Naming", this);
    auto formatLayout = new QFormLayout(formatGroup);
    formatLayout->setLabelAlignment(Qt::AlignRight);
    formatLayout->setSpacing(8);

    m_logModeCombo = new QComboBox(this);
    m_logModeCombo->addItem("Plain Text (Strip ANSI Codes)", "Plain");
    m_logModeCombo->addItem("Raw Stream (Exact Bytes)", "Raw");
    m_logModeCombo->addItem("Timestamped Lines", "Timestamped");
    formatLayout->addRow("Default Log Mode:", m_logModeCombo);

    m_timestampEdit = new QLineEdit(this);
    m_timestampEdit->setPlaceholderText("[yyyy-MM-dd hh:mm:ss] ");
    connect(m_timestampEdit, &QLineEdit::textChanged, this, &LoggingConfigDialog::onTimestampFormatChanged);
    formatLayout->addRow("Timestamp Format:", m_timestampEdit);

    m_timestampPreviewLabel = new QLabel(this);
    m_timestampPreviewLabel->setStyleSheet(helpStyle);
    formatLayout->addRow("", m_timestampPreviewLabel);

    m_patternEdit = new QLineEdit(this);
    m_patternEdit->setPlaceholderText("%Y%M%D_%h%m%s_%n.log");
    formatLayout->addRow("File Name Pattern:", m_patternEdit);

    auto patternHelp = new QLabel("Tokens: %Y (year), %M (month), %D (day), %h (hour), %m (min), %s (sec), %n (session name)", this);
    patternHelp->setStyleSheet(helpStyle);
    formatLayout->addRow("", patternHelp);

    mainLayout->addWidget(formatGroup);

    // 3. Automation Policies
    auto policyGroup = new QGroupBox("Automation & Session Priority", this);
    auto policyLayout = new QVBoxLayout(policyGroup);
    policyLayout->setSpacing(6);

    m_autoLogCheck = new QCheckBox("Automatically start logging whenever a session connects", this);
    policyLayout->addWidget(m_autoLogCheck);

    m_logAppendCheck = new QCheckBox("Append to existing log files instead of overwriting", this);
    policyLayout->addWidget(m_logAppendCheck);

    auto priorityNote = new QLabel("ℹ Session-specific log options in Session Settings take priority over these defaults.", this);
    priorityNote->setStyleSheet(helpStyle);
    policyLayout->addWidget(priorityNote);

    mainLayout->addWidget(policyGroup);

    // 4. Session Storage Location
    auto sessionsGroup = new QGroupBox("Session Configuration File", this);
    auto sessionsLayout = new QHBoxLayout(sessionsGroup);

    m_sessionsFileEdit = new QLineEdit(this);
    m_sessionsFileEdit->setPlaceholderText("~/.niceterm/sessions.json");
    sessionsLayout->addWidget(m_sessionsFileEdit, 1);

    m_browseSessionsBtn = new QToolButton(this);
    m_browseSessionsBtn->setIcon(IconHelper::folderOpenIcon());
    m_browseSessionsBtn->setToolTip("Browse Sessions JSON File...");
    connect(m_browseSessionsBtn, &QToolButton::clicked, this, &LoggingConfigDialog::onBrowseSessionsFile);
    sessionsLayout->addWidget(m_browseSessionsBtn);

    mainLayout->addWidget(sessionsGroup);

    // 5. SSH Client Executable Configuration
    auto sshGroup = new QGroupBox("SSH Client Executable", this);
    auto sshLayout = new QVBoxLayout(sshGroup);
    sshLayout->setSpacing(6);

    auto sshModeLayout = new QHBoxLayout();
    sshModeLayout->addWidget(new QLabel("SSH Binary Selection:", this));
    m_sshModeCombo = new QComboBox(this);
    m_sshModeCombo->addItem("System OpenSSH (Default - 1st Priority)", "System");
    m_sshModeCombo->addItem("Bundled OpenSSH (if available)", "Bundled");
    m_sshModeCombo->addItem("Custom SSH Binary...", "Custom");
    sshModeLayout->addWidget(m_sshModeCombo, 1);
    sshLayout->addLayout(sshModeLayout);

    auto customSshLayout = new QHBoxLayout();
    m_customSshEdit = new QLineEdit(this);
    m_customSshEdit->setPlaceholderText("Path to custom ssh executable (e.g. C:\\Windows\\System32\\OpenSSH\\ssh.exe or /usr/bin/ssh)");
    customSshLayout->addWidget(m_customSshEdit, 1);

    m_browseSshBtn = new QToolButton(this);
    m_browseSshBtn->setIcon(IconHelper::folderOpenIcon());
    m_browseSshBtn->setToolTip("Browse SSH Binary...");
    connect(m_browseSshBtn, &QToolButton::clicked, this, &LoggingConfigDialog::onBrowseSshBinary);
    customSshLayout->addWidget(m_browseSshBtn);
    sshLayout->addLayout(customSshLayout);

    m_sshDetectedLabel = new QLabel(this);
    m_sshDetectedLabel->setStyleSheet(helpStyle);
    sshLayout->addWidget(m_sshDetectedLabel);

    connect(m_sshModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LoggingConfigDialog::onSshModeChanged);
    connect(m_customSshEdit, &QLineEdit::textChanged, this, [this](const QString&) {
        if (m_sshModeCombo->currentData().toString() == "Custom") {
            onSshModeChanged(m_sshModeCombo->currentIndex());
        }
    });

    mainLayout->addWidget(sshGroup);

    mainLayout->addStretch();

    // 5. Action Buttons
    auto btnLayout = new QHBoxLayout();
    m_resetBtn = new QPushButton("Reset to Defaults", this);
    connect(m_resetBtn, &QPushButton::clicked, this, &LoggingConfigDialog::onResetDefaultsClicked);
    btnLayout->addWidget(m_resetBtn);

    btnLayout->addStretch();

    m_cancelBtn = new QPushButton("Cancel", this);
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(m_cancelBtn);

    m_saveBtn = new QPushButton("Save Configurations", this);
    m_saveBtn->setDefault(true);
    m_saveBtn->setStyleSheet(QString("background-color: %1; color: %2; font-weight: bold; padding: 6px 14px; border-radius: %3;")
        .arg(c.accentBlueDark, c.textPrimary, c.borderRadius));
    connect(m_saveBtn, &QPushButton::clicked, this, &LoggingConfigDialog::onSaveClicked);
    btnLayout->addWidget(m_saveBtn);

    mainLayout->addLayout(btnLayout);
}

void LoggingConfigDialog::loadValues() {
    const auto& cfg = AppConfig::instance();
    m_logDirEdit->setText(cfg.logging.defaultLogDirectory);

    int modeIdx = m_logModeCombo->findData(cfg.logging.defaultLogMode);
    if (modeIdx >= 0) {
        m_logModeCombo->setCurrentIndex(modeIdx);
    }

    m_timestampEdit->setText(cfg.logging.timestampFormat);
    onTimestampFormatChanged(cfg.logging.timestampFormat);

    m_patternEdit->setText(cfg.logging.defaultLogFileNamePattern);
    m_autoLogCheck->setChecked(cfg.logging.autoLog);
    m_logAppendCheck->setChecked(cfg.logging.logAppend);

    m_sessionsFileEdit->setText(cfg.sessionConfigPath);

    int sshIdx = m_sshModeCombo->findData(cfg.sshBinaryMode);
    if (sshIdx >= 0) {
        m_sshModeCombo->setCurrentIndex(sshIdx);
    } else {
        m_sshModeCombo->setCurrentIndex(0);
    }
    m_customSshEdit->setText(cfg.customSshPath);
    onSshModeChanged(m_sshModeCombo->currentIndex());
}

void LoggingConfigDialog::onBrowseDirectory() {
    QString dir = QFileDialog::getExistingDirectory(this, "Select Default Log Directory", m_logDirEdit->text());
    if (!dir.isEmpty()) {
        m_logDirEdit->setText(dir);
    }
}

void LoggingConfigDialog::onOpenDirectory() {
    QString dir = m_logDirEdit->text().trimmed();
    if (dir.isEmpty()) {
        dir = AppConfig::defaultLogsDirectory();
    }
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void LoggingConfigDialog::onBrowseSessionsFile() {
    QString file = QFileDialog::getSaveFileName(this, "Select Sessions JSON File", m_sessionsFileEdit->text(),
                                              "JSON Files (*.json);;All Files (*)");
    if (!file.isEmpty()) {
        m_sessionsFileEdit->setText(file);
    }
}

void LoggingConfigDialog::onTimestampFormatChanged(const QString& format) {
    QString fmt = format.trimmed();
    if (fmt.isEmpty()) {
        fmt = "[yyyy-MM-dd hh:mm:ss] ";
    }
    QString preview = QDateTime::currentDateTime().toString(fmt);
    m_timestampPreviewLabel->setText(QString("Preview: %1Line content").arg(preview));
}

void LoggingConfigDialog::onSshModeChanged(int index) {
    QString mode = m_sshModeCombo->itemData(index).toString();
    bool isCustom = (mode == "Custom");
    m_customSshEdit->setEnabled(isCustom);
    m_browseSshBtn->setEnabled(isCustom);

    QString sys = AppConfig::detectSystemSsh();
    QString bnd = AppConfig::detectBundledSsh();
    if (mode == "System") {
        m_sshDetectedLabel->setText(QString("ℹ Active: %1 (System OpenSSH - 1st Priority)").arg(sys));
    } else if (mode == "Bundled") {
        if (!bnd.isEmpty()) {
            m_sshDetectedLabel->setText(QString("ℹ Active: %1 (Bundled OpenSSH)").arg(bnd));
        } else {
            m_sshDetectedLabel->setText(QString("⚠ Bundled OpenSSH not found on disk, will fall back to: %1").arg(sys));
        }
    } else {
        QString custom = m_customSshEdit->text().trimmed();
        m_sshDetectedLabel->setText(custom.isEmpty() ? "ℹ Please specify a custom SSH executable path." : QString("ℹ Custom binary: %1").arg(custom));
    }
}

void LoggingConfigDialog::onBrowseSshBinary() {
    QString filter = "Executables (*.exe);;All Files (*)";
#ifndef Q_OS_WIN
    filter = "All Files (*)";
#endif
    QString file = QFileDialog::getOpenFileName(this, "Select SSH Executable", m_customSshEdit->text(), filter);
    if (!file.isEmpty()) {
        m_customSshEdit->setText(file);
        onSshModeChanged(m_sshModeCombo->currentIndex());
    }
}

void LoggingConfigDialog::onSaveClicked() {
    auto& cfg = AppConfig::instance();

    QString logDir = m_logDirEdit->text().trimmed();
    if (logDir.isEmpty()) {
        logDir = AppConfig::defaultLogsDirectory();
    }
    QDir().mkpath(logDir);
    cfg.logging.defaultLogDirectory = logDir;

    cfg.logging.defaultLogMode = m_logModeCombo->currentData().toString();
    cfg.logging.timestampFormat = m_timestampEdit->text();
    cfg.logging.defaultLogFileNamePattern = m_patternEdit->text().trimmed();
    cfg.logging.autoLog = m_autoLogCheck->isChecked();
    cfg.logging.logAppend = m_logAppendCheck->isChecked();

    QString sessPath = m_sessionsFileEdit->text().trimmed();
    if (!sessPath.isEmpty()) {
        cfg.sessionConfigPath = sessPath;
    }

    cfg.sshBinaryMode = m_sshModeCombo->currentData().toString();
    cfg.customSshPath = m_customSshEdit->text().trimmed();

    if (cfg.save()) {
        accept();
    } else {
        QMessageBox::warning(this, "Save Failed", "Failed to save configuration to app_config.json.");
    }
}

void LoggingConfigDialog::onResetDefaultsClicked() {
    m_logDirEdit->setText(AppConfig::defaultLogsDirectory());
    m_logModeCombo->setCurrentIndex(0);
    m_timestampEdit->setText("[yyyy-MM-dd hh:mm:ss] ");
    onTimestampFormatChanged("[yyyy-MM-dd hh:mm:ss] ");
    m_patternEdit->setText("%Y%M%D_%h%m%s_%n.log");
    m_autoLogCheck->setChecked(false);
    m_logAppendCheck->setChecked(true);
    m_sessionsFileEdit->setText(AppConfig::defaultSessionsPath());
    m_sshModeCombo->setCurrentIndex(0);
    m_customSshEdit->clear();
    onSshModeChanged(0);
}

} // namespace NiceTerm
