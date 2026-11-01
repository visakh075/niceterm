#include "SessionDialog.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../backend/SshConfigParser.h"
#include "../core/TotpGenerator.h"
#include <QTabWidget>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QLabel>

namespace NiceTerm {

SessionDialog::SessionDialog(const SessionConfig& config, QWidget* parent)
    : QDialog(parent), m_config(config)
{
    setWindowTitle(config.name.isEmpty() ? "Session Configuration" : QString("Edit Session: %1").arg(config.name));
    resize(560, 520);
    setupUi();
}

void SessionDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    auto tabs = new QTabWidget(this);

    // ================= TAB 1: Connection & Proxy =================
    auto connTab = new QWidget();
    auto connLayout = new QVBoxLayout(connTab);

    auto generalGroup = new QGroupBox("General Information", connTab);
    auto generalForm = new QFormLayout(generalGroup);

    m_nameEdit = new QLineEdit(m_config.name, generalGroup);
    m_folderEdit = new QLineEdit(m_config.folder, generalGroup);
    m_protocolCombo = new QComboBox(generalGroup);
    m_protocolCombo->addItems({"SSH", "Mock", "Serial"});
    m_protocolCombo->setCurrentText(m_config.protocol);

    generalForm->addRow("Session Name:", m_nameEdit);
    generalForm->addRow("Folder:", m_folderEdit);
    generalForm->addRow("Protocol:", m_protocolCombo);
    connLayout->addWidget(generalGroup);

    auto sshGroup = new QGroupBox("SSH Host & Authentication", connTab);
    auto sshForm = new QFormLayout(sshGroup);

    auto importBtn = new QPushButton("Import from SSH Config...", sshGroup);
    importBtn->setIcon(IconHelper::sshIcon());
    importBtn->setToolTip("Import host parameters from ~/.ssh/config or a custom OpenSSH configuration file");
    connect(importBtn, &QPushButton::clicked, this, &SessionDialog::onImportSshConfigClicked);
    sshForm->addRow("Quick Fill:", importBtn);

    m_hostEdit = new QLineEdit(m_config.host, sshGroup);
    m_portSpin = new QSpinBox(sshGroup);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(m_config.port);

    m_userEdit = new QLineEdit(m_config.username, sshGroup);
    m_authCombo = new QComboBox(sshGroup);
    m_authCombo->addItems({"interactive", "password", "key", "agent"});
    m_authCombo->setCurrentText(m_config.authType);

    m_passwordEdit = new QLineEdit(m_config.password, sshGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText("Enter password to save");

    auto keyLayout = new QHBoxLayout();
    m_keyPathEdit = new QLineEdit(m_config.keyPath, sshGroup);
    auto keyBrowseBtn = new QPushButton("Browse...", sshGroup);
    connect(keyBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseKeyFile);
    keyLayout->addWidget(m_keyPathEdit);
    keyLayout->addWidget(keyBrowseBtn);

    m_initialCommandEdit = new QLineEdit(m_config.initialCommand, sshGroup);
    m_initialCommandEdit->setPlaceholderText("e.g. /bin/zsh, bash -l, tmux new -A -s main, or custom command");
    m_initialCommandEdit->setToolTip("Command or shell to execute immediately on connection (allocates interactive pseudo-terminal)");

    sshForm->addRow("Host / IP:", m_hostEdit);
    sshForm->addRow("Port:", m_portSpin);
    sshForm->addRow("Username:", m_userEdit);
    sshForm->addRow("Auth Method:", m_authCombo);
    sshForm->addRow("Password:", m_passwordEdit);
    sshForm->addRow("Private Key File:", keyLayout);
    sshForm->addRow("Remote Command / Shell:", m_initialCommandEdit);
    connLayout->addWidget(sshGroup);

    // Proxy & Bastion Group
    auto proxyGroup = new QGroupBox("Proxy & Bastion (Jump Host / ProxyCommand)", connTab);
    auto proxyForm = new QFormLayout(proxyGroup);

    m_proxyTypeCombo = new QComboBox(proxyGroup);
    m_proxyTypeCombo->addItem("None (Direct Connection)", "None");
    m_proxyTypeCombo->addItem("ProxyJump (-J)", "ProxyJump");
    m_proxyTypeCombo->addItem("ProxyCommand (-o ProxyCommand)", "ProxyCommand");

    int currentIdx = m_proxyTypeCombo->findData(m_config.proxyType);
    m_proxyTypeCombo->setCurrentIndex(currentIdx >= 0 ? currentIdx : 0);
    connect(m_proxyTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SessionDialog::onProxyTypeChanged);

    // ProxyJump row
    m_proxyJumpWidget = new QWidget(proxyGroup);
    auto jumpLayout = new QHBoxLayout(m_proxyJumpWidget);
    jumpLayout->setContentsMargins(0, 0, 0, 0);
    m_proxyJumpEdit = new QLineEdit(m_config.proxyJump, m_proxyJumpWidget);
    m_proxyJumpEdit->setPlaceholderText("bastion.corp.net or user@bastion:2222");
    jumpLayout->addWidget(m_proxyJumpEdit);

    // ProxyCommand row
    m_proxyCommandWidget = new QWidget(proxyGroup);
    auto cmdLayout = new QHBoxLayout(m_proxyCommandWidget);
    cmdLayout->setContentsMargins(0, 0, 0, 0);
    m_proxyCommandEdit = new QLineEdit(m_config.proxyCommand, m_proxyCommandWidget);
    m_proxyCommandEdit->setPlaceholderText("ssh -W %h:%p bastion or nc -X 5 -x 127.0.0.1:1080 %h %p");
    cmdLayout->addWidget(m_proxyCommandEdit);

    proxyForm->addRow("Proxy Type:", m_proxyTypeCombo);
    proxyForm->addRow("Jump Host (-J):", m_proxyJumpWidget);
    proxyForm->addRow("ProxyCommand:", m_proxyCommandWidget);
    connLayout->addWidget(proxyGroup);

    onProxyTypeChanged(m_proxyTypeCombo->currentIndex());

    connLayout->addStretch();
    tabs->addTab(connTab, "Connection");

    // ================= TAB 2: Advanced SSH =================
    auto advTab = new QWidget();
    auto advLayout = new QVBoxLayout(advTab);

    auto configGroup = new QGroupBox("OpenSSH Config File & Flags", advTab);
    auto configForm = new QFormLayout(configGroup);

    auto cfgFileLayout = new QHBoxLayout();
    m_customConfigFileEdit = new QLineEdit(m_config.customConfigFile, configGroup);
    m_customConfigFileEdit->setPlaceholderText("Default: ~/.ssh/config");
    auto cfgBrowseBtn = new QPushButton("Browse...", configGroup);
    connect(cfgBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseConfigFile);
    auto importCfgBtn = new QPushButton("Import Host...", configGroup);
    importCfgBtn->setToolTip("Import host parameters from this config file into respective fields");
    connect(importCfgBtn, &QPushButton::clicked, this, &SessionDialog::onImportSshConfigClicked);
    cfgFileLayout->addWidget(m_customConfigFileEdit);
    cfgFileLayout->addWidget(cfgBrowseBtn);
    cfgFileLayout->addWidget(importCfgBtn);

    m_forwardAgentCheck = new QCheckBox("Forward SSH Agent (-A)", configGroup);
    m_forwardAgentCheck->setChecked(m_config.forwardAgent);

    m_compressionCheck = new QCheckBox("Enable Compression (-C)", configGroup);
    m_compressionCheck->setChecked(m_config.compression);

    auto sshBinLayout = new QHBoxLayout();
    m_sshBinaryEdit = new QLineEdit(m_config.sshBinary, configGroup);
    m_sshBinaryEdit->setPlaceholderText("Default: App Preference (System OpenSSH)");
    auto sshBinBrowseBtn = new QPushButton("Browse...", configGroup);
    connect(sshBinBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString filter = "Executables (*.exe);;All Files (*)";
#ifndef Q_OS_WIN
        filter = "All Files (*)";
#endif
        QString f = QFileDialog::getOpenFileName(this, "Select SSH Executable", m_sshBinaryEdit->text(), filter);
        if (!f.isEmpty()) {
            m_sshBinaryEdit->setText(f);
        }
    });
    sshBinLayout->addWidget(m_sshBinaryEdit);
    sshBinLayout->addWidget(sshBinBrowseBtn);

    configForm->addRow("Config File (-F):", cfgFileLayout);
    configForm->addRow("SSH Binary:", sshBinLayout);
    configForm->addRow("", m_forwardAgentCheck);
    configForm->addRow("", m_compressionCheck);
    advLayout->addWidget(configGroup);

    auto tunnelsGroup = new QGroupBox("Port Forwarding & Tunnels", advTab);
    auto tunnelsForm = new QFormLayout(tunnelsGroup);

    m_localForwardEdit = new QLineEdit(m_config.localForwards.isEmpty() ? m_config.localForward : m_config.localForwards.join(", "), tunnelsGroup);
    m_localForwardEdit->setPlaceholderText("e.g. 8096:localhost:8096, 9000:localhost:9000 (comma-separated)");

    m_remoteForwardEdit = new QLineEdit(m_config.remoteForwards.isEmpty() ? m_config.remoteForward : m_config.remoteForwards.join(", "), tunnelsGroup);
    m_remoteForwardEdit->setPlaceholderText("e.g. 9000:localhost:9000 (comma-separated)");

    m_dynamicForwardEdit = new QLineEdit(m_config.dynamicForward, tunnelsGroup);
    m_dynamicForwardEdit->setPlaceholderText("e.g. 1080 (Local SOCKS5 proxy port)");

    tunnelsForm->addRow("Local Forward (-L):", m_localForwardEdit);
    tunnelsForm->addRow("Remote Forward (-R):", m_remoteForwardEdit);
    tunnelsForm->addRow("Dynamic SOCKS (-D):", m_dynamicForwardEdit);
    advLayout->addWidget(tunnelsGroup);

    auto extraGroup = new QGroupBox("Additional OpenSSH Options (-o)", advTab);
    auto extraLayout = new QVBoxLayout(extraGroup);
    m_extraOptionsEdit = new QPlainTextEdit(extraGroup);
    m_extraOptionsEdit->setPlaceholderText("Key=Value directives (one per line)\nExample:\nStrictHostKeyChecking=accept-new\nServerAliveCountMax=3");
    m_extraOptionsEdit->setPlainText(m_config.extraOptions.join("\n"));
    m_extraOptionsEdit->setMaximumHeight(80);
    extraLayout->addWidget(m_extraOptionsEdit);
    advLayout->addWidget(extraGroup);

    // 2FA / TOTP Group
    auto totpGroup = new QGroupBox("Two-Factor Authentication (2FA / OTP)", advTab);
    auto totpForm = new QFormLayout(totpGroup);

    m_showGui2FaCheck = new QCheckBox("Prompt for 2FA in NiceTerm dialog (instead of shell text)", totpGroup);
    m_showGui2FaCheck->setChecked(m_config.showGui2FaPrompt);

    m_totpSecretEdit = new QLineEdit(m_config.totpSecret, totpGroup);
    m_totpSecretEdit->setPlaceholderText("Optional Base32 secret (e.g. JBSWY3DPEHPK3PXP)");

    m_autoSubmit2FaCheck = new QCheckBox("Auto-submit generated 2FA code on server prompt", totpGroup);
    m_autoSubmit2FaCheck->setChecked(m_config.autoSubmit2Fa);

    auto testLayout = new QHBoxLayout();
    auto testBtn = new QPushButton("Test 2FA Secret", totpGroup);
    connect(testBtn, &QPushButton::clicked, this, &SessionDialog::onTestTotpClicked);
    m_totpPreviewLabel = new QLabel(totpGroup);
    m_totpPreviewLabel->setStyleSheet(Theme::sessionDialogTotpPreviewStyle(true));
    testLayout->addWidget(testBtn);
    testLayout->addWidget(m_totpPreviewLabel);
    testLayout->addStretch();

    totpForm->addRow("", m_showGui2FaCheck);
    totpForm->addRow("TOTP Secret Key:", m_totpSecretEdit);
    totpForm->addRow("", m_autoSubmit2FaCheck);
    totpForm->addRow("", testLayout);
    advLayout->addWidget(totpGroup);

    advLayout->addStretch();
    tabs->addTab(advTab, "Advanced SSH");

    // ================= TAB 3: Terminal Appearance =================
    auto termTab = new QWidget();
    auto termLayout = new QVBoxLayout(termTab);
    auto termGroup = new QGroupBox("Terminal Emulation & Font", termTab);
    auto termForm = new QFormLayout(termGroup);

    m_fontCombo = new QFontComboBox(termGroup);
    m_fontCombo->setFontFilters(QFontComboBox::MonospacedFonts);
    m_fontCombo->setCurrentFont(QFont(m_config.fontFamily));

    m_fontSizeSpin = new QSpinBox(termGroup);
    m_fontSizeSpin->setRange(6, 48);
    m_fontSizeSpin->setValue(m_config.fontSize);

    m_schemeCombo = new QComboBox(termGroup);
    m_schemeCombo->addItems({"NiceTerm Dark", "TeraTerm Green", "Solarized Dark", "Classic Light"});
    m_schemeCombo->setCurrentText(m_config.colorScheme);

    m_cursorShapeCombo = new QComboBox(termGroup);
    m_cursorShapeCombo->addItems({"Block", "Underline", "Bar"});
    m_cursorShapeCombo->setCurrentText(m_config.cursorShape);

    m_cursorBlinkCheck = new QCheckBox("Blink cursor", termGroup);
    m_cursorBlinkCheck->setChecked(m_config.cursorBlink);

    m_scrollbackSpin = new QSpinBox(termGroup);
    m_scrollbackSpin->setRange(100, 1000000);
    m_scrollbackSpin->setSingleStep(1000);
    m_scrollbackSpin->setValue(m_config.scrollbackLines);

    termForm->addRow("Font Family:", m_fontCombo);
    termForm->addRow("Font Size (pt):", m_fontSizeSpin);
    termForm->addRow("Color Scheme:", m_schemeCombo);
    termForm->addRow("Cursor Shape:", m_cursorShapeCombo);
    termForm->addRow("", m_cursorBlinkCheck);
    termForm->addRow("Scrollback (lines):", m_scrollbackSpin);

    termLayout->addWidget(termGroup);
    termLayout->addStretch();
    tabs->addTab(termTab, "Terminal");

    // ================= TAB 4: Logging =================
    auto logTab = new QWidget();
    auto logLayout = new QVBoxLayout(logTab);
    auto logGroup = new QGroupBox("Session Logging (Tera Term Style)", logTab);
    auto logForm = new QFormLayout(logGroup);

    m_autoLogCheck = new QCheckBox("Automatically start logging on connection", logGroup);
    m_autoLogCheck->setChecked(m_config.autoLog);

    auto dirLayout = new QHBoxLayout();
    m_logDirEdit = new QLineEdit(m_config.logDirectory, logGroup);
    m_logDirEdit->setPlaceholderText("Default: User Home / Logs");
    auto dirBrowseBtn = new QPushButton("Browse...", logGroup);
    connect(dirBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseLogDirectory);
    dirLayout->addWidget(m_logDirEdit);
    dirLayout->addWidget(dirBrowseBtn);

    m_logPatternEdit = new QLineEdit(m_config.logFileNamePattern, logGroup);
    m_logPatternEdit->setToolTip("%Y: Year, %m: Month, %d: Day, %H: Hour, %M: Minute, {session}: Name");

    m_logModeCombo = new QComboBox(logGroup);
    m_logModeCombo->addItems({"Plain", "Raw", "Timestamped"});
    m_logModeCombo->setCurrentText(m_config.logMode);

    logForm->addRow("", m_autoLogCheck);
    logForm->addRow("Log Directory:", dirLayout);
    logForm->addRow("Filename Pattern:", m_logPatternEdit);
    logForm->addRow("Log Format:", m_logModeCombo);

    logLayout->addWidget(logGroup);
    logLayout->addStretch();
    tabs->addTab(logTab, "Logging");

    mainLayout->addWidget(tabs);

    // Dialog Buttons
    auto btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto okBtn = btnBox->button(QDialogButtonBox::Ok)) {
        okBtn->setDefault(true);
    }
    connect(btnBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(btnBox);
}

void SessionDialog::onProxyTypeChanged(int index) {
    QString type = m_proxyTypeCombo->itemData(index).toString();
    m_proxyJumpWidget->setVisible(type == "ProxyJump");
    m_proxyCommandWidget->setVisible(type == "ProxyCommand");
}

void SessionDialog::browseKeyFile() {
    QString file = QFileDialog::getOpenFileName(this, "Select Private Key File", QDir::homePath(),
                                                "Key Files (*.pem *.id_rsa *.key *.*);;All Files (*)");
    if (!file.isEmpty()) {
        m_keyPathEdit->setText(file);
    }
}

void SessionDialog::browseConfigFile() {
    QString file = QFileDialog::getOpenFileName(this, "Select OpenSSH Configuration File", QDir::homePath() + "/.ssh",
                                                "SSH Config Files (*config* *.*);;All Files (*)");
    if (!file.isEmpty()) {
        m_customConfigFileEdit->setText(file);
    }
}

void SessionDialog::browseLogDirectory() {
    QString dir = QFileDialog::getExistingDirectory(this, "Select Log Directory", QDir::homePath());
    if (!dir.isEmpty()) {
        m_logDirEdit->setText(dir);
    }
}

void SessionDialog::onTestTotpClicked() {
    QString secret = m_totpSecretEdit->text().trimmed();
    if (secret.isEmpty()) {
        m_totpPreviewLabel->setText("Please enter a secret key.");
        m_totpPreviewLabel->setStyleSheet(Theme::sessionDialogTotpPreviewStyle(false));
        return;
    }
    QString code = TotpGenerator::generateTotp(secret);
    if (code.isEmpty()) {
        m_totpPreviewLabel->setText("Invalid Base32 secret key!");
        m_totpPreviewLabel->setStyleSheet(Theme::sessionDialogTotpPreviewStyle(false));
    } else {
        int rem = TotpGenerator::secondsRemaining();
        m_totpPreviewLabel->setText(QString("Code: %1 (%2s)").arg(code).arg(rem));
        m_totpPreviewLabel->setStyleSheet(Theme::sessionDialogTotpPreviewStyle(true));
    }
}

SessionConfig SessionDialog::sessionConfig() const {
    SessionConfig cfg = m_config;
    cfg.name = m_nameEdit->text().trimmed();
    cfg.folder = m_folderEdit->text().trimmed();
    cfg.protocol = m_protocolCombo->currentText();

    cfg.host = m_hostEdit->text().trimmed();
    cfg.port = m_portSpin->value();
    cfg.username = m_userEdit->text().trimmed();
    cfg.authType = m_authCombo->currentText();
    cfg.password = m_passwordEdit ? m_passwordEdit->text() : "";
    cfg.initialCommand = m_initialCommandEdit ? m_initialCommandEdit->text().trimmed() : "";
    cfg.keyPath = m_keyPathEdit->text().trimmed();

    cfg.proxyType = m_proxyTypeCombo->currentData().toString();
    cfg.proxyJump = m_proxyJumpEdit->text().trimmed();
    cfg.proxyCommand = m_proxyCommandEdit->text().trimmed();

    cfg.customConfigFile = m_customConfigFileEdit->text().trimmed();
    cfg.sshBinary = m_sshBinaryEdit->text().trimmed();
    cfg.forwardAgent = m_forwardAgentCheck->isChecked();
    cfg.compression = m_compressionCheck->isChecked();
    cfg.localForward = m_localForwardEdit->text().trimmed();
    cfg.localForwards = SshConfigParser::parseForwardList(m_localForwardEdit->text());
    cfg.remoteForward = m_remoteForwardEdit->text().trimmed();
    cfg.remoteForwards = SshConfigParser::parseForwardList(m_remoteForwardEdit->text());
    cfg.dynamicForward = m_dynamicForwardEdit->text().trimmed();

    cfg.totpSecret = m_totpSecretEdit->text().trimmed();
    cfg.autoSubmit2Fa = m_autoSubmit2FaCheck->isChecked();
    cfg.showGui2FaPrompt = m_showGui2FaCheck->isChecked();

    cfg.extraOptions.clear();
    QStringList rawOpts = m_extraOptionsEdit->toPlainText().split('\n', Qt::SkipEmptyParts);
    for (const QString& opt : rawOpts) {
        QString trimmed = opt.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith('#')) {
            cfg.extraOptions.append(trimmed);
        }
    }

    cfg.fontFamily = m_fontCombo->currentFont().family();
    cfg.fontSize = m_fontSizeSpin->value();
    cfg.colorScheme = m_schemeCombo->currentText();
    cfg.cursorShape = m_cursorShapeCombo->currentText();
    cfg.cursorBlink = m_cursorBlinkCheck->isChecked();
    cfg.scrollbackLines = m_scrollbackSpin->value();

    cfg.autoLog = m_autoLogCheck->isChecked();
    cfg.logDirectory = m_logDirEdit->text().trimmed();
    cfg.logFileNamePattern = m_logPatternEdit->text().trimmed();
    cfg.logMode = m_logModeCombo->currentText();

    return cfg;
}

void SessionDialog::populateFromConfig(const SessionConfig& cfg) {
    if (!cfg.name.isEmpty()) {
        m_nameEdit->setText(cfg.name);
    }
    if (!cfg.host.isEmpty()) {
        m_hostEdit->setText(cfg.host);
    }
    if (cfg.port > 0) {
        m_portSpin->setValue(cfg.port);
    }
    if (!cfg.username.isEmpty()) {
        m_userEdit->setText(cfg.username);
    }
    if (!cfg.authType.isEmpty()) {
        m_authCombo->setCurrentText(cfg.authType);
    }
    if (!cfg.keyPath.isEmpty()) {
        m_keyPathEdit->setText(cfg.keyPath);
    }
    if (!cfg.password.isEmpty()) {
        m_passwordEdit->setText(cfg.password);
    }
    if (m_initialCommandEdit) {
        m_initialCommandEdit->setText(cfg.initialCommand);
    }

    // Proxy & Bastion
    int proxyIdx = m_proxyTypeCombo->findData(cfg.proxyType);
    if (proxyIdx >= 0) {
        m_proxyTypeCombo->setCurrentIndex(proxyIdx);
    } else {
        m_proxyTypeCombo->setCurrentIndex(0);
    }
    m_proxyJumpEdit->setText(cfg.proxyJump);
    m_proxyCommandEdit->setText(cfg.proxyCommand);
    onProxyTypeChanged(m_proxyTypeCombo->currentIndex());

    // Advanced SSH & Config File
    if (!cfg.customConfigFile.isEmpty()) {
        m_customConfigFileEdit->setText(cfg.customConfigFile);
    }
    if (!cfg.sshBinary.isEmpty()) {
        m_sshBinaryEdit->setText(cfg.sshBinary);
    }
    m_forwardAgentCheck->setChecked(cfg.forwardAgent);
    m_compressionCheck->setChecked(cfg.compression);

    m_localForwardEdit->setText(!cfg.localForwards.isEmpty() ? cfg.localForwards.join(", ") : cfg.localForward);
    m_remoteForwardEdit->setText(!cfg.remoteForwards.isEmpty() ? cfg.remoteForwards.join(", ") : cfg.remoteForward);
    m_dynamicForwardEdit->setText(cfg.dynamicForward);

    if (!cfg.extraOptions.isEmpty()) {
        m_extraOptionsEdit->setPlainText(cfg.extraOptions.join('\n'));
    }
}

void SessionDialog::onImportSshConfigClicked() {
    QString defaultPath = SshConfigParser::defaultSshConfigPath();
    QString filePath = defaultPath;

    if (m_customConfigFileEdit && !m_customConfigFileEdit->text().trimmed().isEmpty() &&
        QFile::exists(m_customConfigFileEdit->text().trimmed())) {
        filePath = m_customConfigFileEdit->text().trimmed();
    } else if (!QFile::exists(defaultPath)) {
        filePath = QFileDialog::getOpenFileName(this, "Select OpenSSH Config File", QDir::homePath(),
                                                "SSH Config (*config* *.*);;All Files (*)");
        if (filePath.isEmpty()) return;
    } else {
        auto reply = QMessageBox::question(
            this, "OpenSSH Config Source",
            QString("Import host configurations from default location?\n%1\n\nClick Yes to use default, or No to browse another file.").arg(defaultPath),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (reply == QMessageBox::Cancel) {
            return;
        } else if (reply == QMessageBox::No) {
            filePath = QFileDialog::getOpenFileName(this, "Select OpenSSH Config File", QDir::homePath(),
                                                    "SSH Config (*config* *.*);;All Files (*)");
            if (filePath.isEmpty()) return;
        }
    }

    auto entries = SshConfigParser::parseFile(filePath);
    if (entries.isEmpty()) {
        QMessageBox::warning(this, "Import OpenSSH Config", "No valid Host definitions were found in:\n" + filePath);
        return;
    }

    SshConfigEntry selectedEntry;
    if (entries.size() == 1) {
        selectedEntry = entries.first();
    } else {
        QDialog selectDlg(this);
        selectDlg.setWindowTitle("Select Host to Import");
        selectDlg.setMinimumWidth(460);
        auto dlgLayout = new QVBoxLayout(&selectDlg);

        auto infoLabel = new QLabel(QString("Found %1 hosts in %2.\nChoose a host to populate into the current session:").arg(entries.size()).arg(QFileInfo(filePath).fileName()), &selectDlg);
        dlgLayout->addWidget(infoLabel);

        auto combo = new QComboBox(&selectDlg);
        for (int i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            QString desc = QString("%1 (%2%3%4)")
                .arg(e.hostPattern)
                .arg(e.user.isEmpty() ? "" : (e.user + "@"))
                .arg(e.hostName.isEmpty() ? e.hostPattern : e.hostName)
                .arg(e.port > 0 && e.port != 22 ? QString(":%1").arg(e.port) : "");
            combo->addItem(desc, i);
        }
        dlgLayout->addWidget(combo);

        auto btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &selectDlg);
        connect(btnBox, &QDialogButtonBox::accepted, &selectDlg, &QDialog::accept);
        connect(btnBox, &QDialogButtonBox::rejected, &selectDlg, &QDialog::reject);
        dlgLayout->addWidget(btnBox);

        if (selectDlg.exec() != QDialog::Accepted) {
            return;
        }
        int idx = combo->currentData().toInt();
        selectedEntry = entries.value(idx);
    }

    SessionConfig cfg = SshConfigParser::entryToSessionConfig(selectedEntry, m_folderEdit ? m_folderEdit->text() : "SSH Config");
    if (filePath != SshConfigParser::defaultSshConfigPath()) {
        cfg.customConfigFile = filePath;
    }
    populateFromConfig(cfg);

    QMessageBox::information(this, "Host Imported",
        QString("Successfully populated fields for '%1' (%2)!\nClick OK/Save to save this session.").arg(selectedEntry.hostPattern).arg(selectedEntry.hostName.isEmpty() ? selectedEntry.hostPattern : selectedEntry.hostName));
}

} // namespace NiceTerm
