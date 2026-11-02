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
    resize(620, 500);

    setupUi();
    loadValues();
}

void LoggingConfigDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(14);

    const auto& c = Theme::colors();
    QString helpStyle = QString("color: %1; font-size: 11px;").arg(c.textMuted);

    auto tabWidget = new QTabWidget(this);

    // ================= TAB 1: Terminal Font =================
    auto fontTab = new QWidget(tabWidget);
    auto fontTabLayout = new QVBoxLayout(fontTab);
    fontTabLayout->setContentsMargins(12, 12, 12, 12);
    fontTabLayout->setSpacing(12);

    auto fontGroup = new QGroupBox("Default Terminal Font & Appearance", fontTab);
    auto fontForm = new QFormLayout(fontGroup);
    fontForm->setLabelAlignment(Qt::AlignRight);
    fontForm->setSpacing(10);

    m_terminalFontCombo = new QFontComboBox(fontGroup);
    m_terminalFontCombo->setFontFilters(QFontComboBox::MonospacedFonts);
    connect(m_terminalFontCombo, &QFontComboBox::currentFontChanged, this, &LoggingConfigDialog::updateFontPreview);
    fontForm->addRow("Font Family:", m_terminalFontCombo);

    m_terminalFontSizeSpin = new QSpinBox(fontGroup);
    m_terminalFontSizeSpin->setRange(6, 48);
    m_terminalFontSizeSpin->setValue(11);
    m_terminalFontSizeSpin->setSuffix(" pt");
    connect(m_terminalFontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &LoggingConfigDialog::updateFontPreview);
    fontForm->addRow("Font Size:", m_terminalFontSizeSpin);

    auto fontNote = new QLabel("Nerd Fonts or Powerline-patched monospace fonts are recommended for shells like fish, zsh, and starship to render icons and prompt arrows cleanly.", fontGroup);
    fontNote->setStyleSheet(helpStyle);
    fontNote->setWordWrap(true);
    fontForm->addRow("", fontNote);

    fontTabLayout->addWidget(fontGroup);

    // Live Font Preview Box
    auto previewGroup = new QGroupBox("Live Font Preview", fontTab);
    auto previewLayout = new QVBoxLayout(previewGroup);
    m_fontPreviewLabel = new QLabel(previewGroup);
    m_fontPreviewLabel->setStyleSheet(QString(
        "background-color: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 10px;"
    ).arg(c.bgActive, c.textPrimary, c.borderSubtle));
    m_fontPreviewLabel->setText(
        "hermit@niceterm:~$ git status [main ✓]\n"
        "0123456789 ABCDEF |!@#$%^&*()_+-=[]{}|;':\",.<>?/\n"
        "Box: ┌─┬─┐ │ ├─┼─┤ │ └─┴─┘  Glyphs:    "
    );
    m_fontPreviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    previewLayout->addWidget(m_fontPreviewLabel);
    fontTabLayout->addWidget(previewGroup);
    fontTabLayout->addStretch();

    tabWidget->addTab(fontTab, "Terminal Font");

    // ================= TAB 2: SSH Client =================
    auto sshTab = new QWidget(tabWidget);
    auto sshTabLayout = new QVBoxLayout(sshTab);
    sshTabLayout->setContentsMargins(12, 12, 12, 12);
    sshTabLayout->setSpacing(12);

    auto sshGroup = new QGroupBox("SSH Client Executable", sshTab);
    auto sshLayout = new QVBoxLayout(sshGroup);
    sshLayout->setSpacing(8);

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
    m_customSshEdit->setPlaceholderText("Path to custom ssh executable (e.g. /usr/bin/ssh or C:\\Windows\\System32\\OpenSSH\\ssh.exe)");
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

    sshTabLayout->addWidget(sshGroup);
    sshTabLayout->addStretch();
    tabWidget->addTab(sshTab, "SSH Client");

    // ================= TAB 3: Logging & Automation =================
    auto logTab = new QWidget(tabWidget);
    auto logTabLayout = new QVBoxLayout(logTab);
    logTabLayout->setContentsMargins(12, 12, 12, 12);
    logTabLayout->setSpacing(12);

    // 1. Log Storage Group
    auto storageGroup = new QGroupBox("Default Log Directory", logTab);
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

    logTabLayout->addWidget(storageGroup);

    // 2. Log Format & Rules Group
    auto formatGroup = new QGroupBox("Log Mode & File Naming", logTab);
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

    logTabLayout->addWidget(formatGroup);

    // 3. Automation Policies
    auto policyGroup = new QGroupBox("Automation Policies", logTab);
    auto policyLayout = new QVBoxLayout(policyGroup);
    policyLayout->setSpacing(6);

    m_autoLogCheck = new QCheckBox("Automatically start logging whenever a session connects", this);
    policyLayout->addWidget(m_autoLogCheck);

    m_logAppendCheck = new QCheckBox("Append to existing log files instead of overwriting", this);
    policyLayout->addWidget(m_logAppendCheck);

    auto priorityNote = new QLabel("ℹ Session-specific log options in Session Settings take priority over these defaults.", this);
    priorityNote->setStyleSheet(helpStyle);
    policyLayout->addWidget(priorityNote);

    logTabLayout->addWidget(policyGroup);
    logTabLayout->addStretch();
    tabWidget->addTab(logTab, "Logging");

    // ================= TAB 4: Session Storage =================
    auto storageTab = new QWidget(tabWidget);
    auto storageTabLayout = new QVBoxLayout(storageTab);
    storageTabLayout->setContentsMargins(12, 12, 12, 12);
    storageTabLayout->setSpacing(12);

    auto sessionsGroup = new QGroupBox("Session Configuration File", storageTab);
    auto sessionsLayout = new QHBoxLayout(sessionsGroup);

    m_sessionsFileEdit = new QLineEdit(this);
    m_sessionsFileEdit->setPlaceholderText("~/.niceterm/sessions.json");
    sessionsLayout->addWidget(m_sessionsFileEdit, 1);

    m_browseSessionsBtn = new QToolButton(this);
    m_browseSessionsBtn->setIcon(IconHelper::folderOpenIcon());
    m_browseSessionsBtn->setToolTip("Browse Sessions JSON File...");
    connect(m_browseSessionsBtn, &QToolButton::clicked, this, &LoggingConfigDialog::onBrowseSessionsFile);
    sessionsLayout->addWidget(m_browseSessionsBtn);

    storageTabLayout->addWidget(sessionsGroup);
    storageTabLayout->addStretch();
    tabWidget->addTab(storageTab, "Storage");

    mainLayout->addWidget(tabWidget, 1);

    // Action Buttons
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

void LoggingConfigDialog::updateFontPreview() {
    if (!m_fontPreviewLabel || !m_terminalFontCombo || !m_terminalFontSizeSpin) return;
    QFont f = m_terminalFontCombo->currentFont();
    f.setPointSize(m_terminalFontSizeSpin->value());
    f.setStyleHint(QFont::Monospace);
    m_fontPreviewLabel->setFont(f);
}

void LoggingConfigDialog::loadValues() {
    const auto& cfg = AppConfig::instance();

    // Terminal Font
    QString fontFam = cfg.font.terminalFontFamily.isEmpty() ? "Monospace" : cfg.font.terminalFontFamily;
    m_terminalFontCombo->setCurrentFont(QFont(fontFam));
    m_terminalFontSizeSpin->setValue(cfg.font.terminalFontSize > 0 ? cfg.font.terminalFontSize : 11);
    updateFontPreview();

    // Log Storage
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
    QString file = QFileDialog::getOpenFileName(this, "Select Session Configuration File",
                                               m_sessionsFileEdit->text(), "JSON Files (*.json);;All Files (*)");
    if (!file.isEmpty()) {
        m_sessionsFileEdit->setText(file);
    }
}

void LoggingConfigDialog::onTimestampFormatChanged(const QString& format) {
    if (format.isEmpty()) {
        m_timestampPreviewLabel->setText("Preview: (empty)");
    } else {
        QString preview = QDateTime::currentDateTime().toString(format);
        m_timestampPreviewLabel->setText(QString("Preview: %1").arg(preview));
    }
}

void LoggingConfigDialog::onSshModeChanged(int index) {
    QString mode = m_sshModeCombo->itemData(index).toString();
    QString sys = AppConfig::detectSystemSsh();
    QString bnd = AppConfig::detectBundledSsh();

    if (mode == "System") {
        m_customSshEdit->setEnabled(false);
        m_browseSshBtn->setEnabled(false);
        if (!sys.isEmpty()) {
            m_sshDetectedLabel->setText(QString("Detected System OpenSSH: %1").arg(sys));
        } else {
            m_sshDetectedLabel->setText("System OpenSSH not found in PATH.");
        }
    } else if (mode == "Bundled") {
        m_customSshEdit->setEnabled(false);
        m_browseSshBtn->setEnabled(false);
        if (!bnd.isEmpty()) {
            m_sshDetectedLabel->setText(QString("Detected Bundled OpenSSH: %1").arg(bnd));
        } else {
            m_sshDetectedLabel->setText("Bundled OpenSSH not available in application directory.");
        }
    } else { // Custom
        m_customSshEdit->setEnabled(true);
        m_browseSshBtn->setEnabled(true);
        QString customPath = m_customSshEdit->text().trimmed();
        if (customPath.isEmpty()) {
            m_sshDetectedLabel->setText("Please specify custom ssh binary path.");
        } else if (QFile::exists(customPath)) {
            m_sshDetectedLabel->setText(QString("Valid custom SSH binary: %1").arg(customPath));
        } else {
            m_sshDetectedLabel->setText("Custom binary not found at specified path.");
        }
    }
}

void LoggingConfigDialog::onBrowseSshBinary() {
    QString file = QFileDialog::getOpenFileName(this, "Select Custom SSH Binary",
                                               m_customSshEdit->text(),
#ifdef Q_OS_WIN
                                               "Executable Files (*.exe);;All Files (*)"
#else
                                               "All Files (*)"
#endif
    );
    if (!file.isEmpty()) {
        m_customSshEdit->setText(file);
    }
}

void LoggingConfigDialog::onSaveClicked() {
    auto& cfg = AppConfig::instance();

    // Terminal Font
    cfg.font.terminalFontFamily = m_terminalFontCombo->currentFont().family();
    cfg.font.terminalFontSize = m_terminalFontSizeSpin->value();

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
    m_terminalFontCombo->setCurrentFont(QFont("Monospace"));
    m_terminalFontSizeSpin->setValue(11);
    updateFontPreview();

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
