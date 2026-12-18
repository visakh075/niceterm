#include "SessionDialog.h"
#include "KeyVaultDialog.h"
#include "../core/ConfigManager.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../core/AppConfig.h"
#include "../backend/SshConfigParser.h"
#include "../backend/SerialBackend.h"
#include "../backend/SerialDeviceResolver.h"
#include "../backend/LocalBackend.h"
#include "../core/TotpGenerator.h"
#include <QTabWidget>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QRadioButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QLabel>
#include <QScrollArea>
#include <QFrame>

namespace NiceTerm {

SessionDialog::SessionDialog(const SessionConfig& config, QWidget* parent)
    : QDialog(parent), m_config(config)
{
    setWindowTitle(config.name.isEmpty() ? "Session Configuration" : QString("Edit Session: %1").arg(config.name));
    setSizeGripEnabled(true);
    setMinimumSize(480, 400);
    resize(640, 640);
    setupUi();
    populateFromConfig(m_config);
}

void SessionDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    m_tabWidget = new QTabWidget(this);
    auto wrapInScroll = [](QWidget* page) {
        auto scroll = new QScrollArea();
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(page);
        return scroll;
    };

    // ================= TAB 1: Connection & Proxy =================
    auto connTab = new QWidget();
    auto connLayout = new QVBoxLayout(connTab);

    auto generalGroup = new QGroupBox("General Information", connTab);
    auto generalForm = new QFormLayout(generalGroup);

    m_nameEdit = new QLineEdit(m_config.name, generalGroup);
    m_folderEdit = new QLineEdit(m_config.folder, generalGroup);
    m_protocolCombo = new QComboBox(generalGroup);
    m_protocolCombo->addItems({"SSH", "SFTP", "Serial", "Local", "Mock"});
    m_protocolCombo->setCurrentText(m_config.protocol);
    connect(m_protocolCombo, &QComboBox::currentTextChanged, this, &SessionDialog::onProtocolChanged);

    generalForm->addRow("Session Name:", m_nameEdit);
    generalForm->addRow("Folder:", m_folderEdit);
    generalForm->addRow("Protocol:", m_protocolCombo);
    connLayout->addWidget(generalGroup);

    m_sshGroup = new QGroupBox("SSH Host && Authentication", connTab);
    auto sshForm = new QFormLayout(m_sshGroup);

    auto importBtn = new QPushButton(IconHelper::sshIcon(), "Import from SSH Config...", m_sshGroup);
    importBtn->setIcon(IconHelper::sshIcon());
    importBtn->setToolTip("Import host parameters from ~/.ssh/config or a custom OpenSSH configuration file");
    connect(importBtn, &QPushButton::clicked, this, &SessionDialog::onImportSshConfigClicked);
    sshForm->addRow("Quick Fill:", importBtn);

    m_hostEdit = new QLineEdit(m_config.host, m_sshGroup);
    m_portSpin = new QSpinBox(m_sshGroup);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(m_config.port);

    m_userEdit = new QLineEdit(m_config.username, m_sshGroup);
    m_authCombo = new QComboBox(m_sshGroup);
    m_authCombo->addItems({"interactive", "keyboard-interactive", "password", "key", "agent"});
    m_authCombo->setCurrentText(m_config.authType.isEmpty() ? "interactive" : m_config.authType);
    connect(m_authCombo, &QComboBox::currentTextChanged, this, &SessionDialog::onAuthTypeChanged);

    m_passwordEdit = new QLineEdit(m_config.password, m_sshGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText("Enter password to save");
    onAuthTypeChanged(m_authCombo->currentText());

    auto keyLayout = new QHBoxLayout();
    m_keyPathEdit = new QLineEdit(m_config.keyPath, m_sshGroup);
    auto keyBrowseBtn = new QPushButton(IconHelper::folderOpenIcon(), "Browse...", m_sshGroup);
    auto keyImportVaultBtn = new QPushButton(IconHelper::lockIcon(), "Import to Vault", m_sshGroup);
    keyImportVaultBtn->setToolTip("Import this external key file into the encrypted Key Vault and select it");
    connect(keyBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseKeyFile);
    keyLayout->addWidget(m_keyPathEdit);
    keyLayout->addWidget(keyBrowseBtn);
    keyLayout->addWidget(keyImportVaultBtn);

    auto vaultLayout = new QHBoxLayout();
    m_embeddedKeyCombo = new QComboBox(m_sshGroup);
    auto populateVaultCombo = [this](const QString& selectId) {
        m_embeddedKeyCombo->clear();
        m_embeddedKeyCombo->addItem("(None - Use External Key File)", "");
        const auto keys = ConfigManager::instance().embeddedKeys();
        for (const auto& k : keys) {
            m_embeddedKeyCombo->addItem(QString("%1 (%2)").arg(k.name, k.keyType), k.id);
        }
        int idx = m_embeddedKeyCombo->findData(selectId);
        m_embeddedKeyCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    };
    populateVaultCombo(m_config.embeddedKeyId);
    connect(keyImportVaultBtn, &QPushButton::clicked, this, [this, populateVaultCombo]() {
        QString path = m_keyPathEdit->text().trimmed();
        if (path.isEmpty()) {
            browseKeyFile();
            path = m_keyPathEdit->text().trimmed();
            if (path.isEmpty()) return;
        }
        QString newKeyId;
        if (KeyVaultDialog::importKeyFromFile(this, path, &newKeyId) && !newKeyId.isEmpty()) {
            populateVaultCombo(newKeyId);
        }
    });
    auto manageVaultBtn = new QPushButton(IconHelper::lockIcon(), "Vault...", m_sshGroup);
    connect(manageVaultBtn, &QPushButton::clicked, this, [this, populateVaultCombo]() {
        QString curId = m_embeddedKeyCombo->currentData().toString();
        KeyVaultDialog dlg(this);
        dlg.exec();
        populateVaultCombo(curId);
    });
    vaultLayout->addWidget(m_embeddedKeyCombo, 1);
    vaultLayout->addWidget(manageVaultBtn);

    m_initialCommandEdit = new QLineEdit(m_config.initialCommand, m_sshGroup);
    m_initialCommandEdit->setPlaceholderText("e.g. /bin/zsh, bash -l, tmux new -A -s main, or custom command");
    m_initialCommandEdit->setToolTip("Command or shell to execute immediately on connection (allocates interactive pseudo-terminal)");

    sshForm->addRow("Host / IP:", m_hostEdit);
    sshForm->addRow("Port:", m_portSpin);
    sshForm->addRow("Username:", m_userEdit);
    sshForm->addRow("Auth Method:", m_authCombo);
    sshForm->addRow("Password:", m_passwordEdit);
    sshForm->addRow("Private Key File:", keyLayout);
    sshForm->addRow("Embedded Key (Vault):", vaultLayout);
    sshForm->addRow("Remote Command / Shell:", m_initialCommandEdit);
    connLayout->addWidget(m_sshGroup);

    // Proxy & Bastion Group
    m_proxyGroup = new QGroupBox("Proxy && Bastion (Jump Host / ProxyCommand)", connTab);
    auto proxyForm = new QFormLayout(m_proxyGroup);

    m_proxyTypeCombo = new QComboBox(m_proxyGroup);
    m_proxyTypeCombo->addItem("None (Direct Connection)", "None");
    m_proxyTypeCombo->addItem("ProxyJump (-J)", "ProxyJump");
    m_proxyTypeCombo->addItem("ProxyCommand (-o ProxyCommand)", "ProxyCommand");

    int currentIdx = m_proxyTypeCombo->findData(m_config.proxyType);
    m_proxyTypeCombo->setCurrentIndex(currentIdx >= 0 ? currentIdx : 0);
    connect(m_proxyTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SessionDialog::onProxyTypeChanged);

    // ProxyJump row
    m_proxyJumpWidget = new QWidget(m_proxyGroup);
    auto jumpLayout = new QHBoxLayout(m_proxyJumpWidget);
    jumpLayout->setContentsMargins(0, 0, 0, 0);
    m_proxyJumpEdit = new QLineEdit(m_config.proxyJump, m_proxyJumpWidget);
    m_proxyJumpEdit->setPlaceholderText("bastion.corp.net or user@bastion:2222");
    jumpLayout->addWidget(m_proxyJumpEdit);

    // ProxyCommand row
    m_proxyCommandWidget = new QWidget(m_proxyGroup);
    auto cmdLayout = new QHBoxLayout(m_proxyCommandWidget);
    cmdLayout->setContentsMargins(0, 0, 0, 0);
    m_proxyCommandEdit = new QLineEdit(m_config.proxyCommand, m_proxyCommandWidget);
    m_proxyCommandEdit->setPlaceholderText("ssh -W %h:%p bastion or nc -X 5 -x 127.0.0.1:1080 %h %p");
    cmdLayout->addWidget(m_proxyCommandEdit);

    proxyForm->addRow("Proxy Type:", m_proxyTypeCombo);
    proxyForm->addRow("Jump Host (-J):", m_proxyJumpWidget);
    proxyForm->addRow("ProxyCommand:", m_proxyCommandWidget);
    connLayout->addWidget(m_proxyGroup);

    onProxyTypeChanged(m_proxyTypeCombo->currentIndex());

    // ================= Serial Port Settings Group =================
    m_serialGroup = new QGroupBox("Serial Port Settings", connTab);
    auto serialForm = new QFormLayout(m_serialGroup);

    auto portLayout = new QHBoxLayout();
    m_serialPortCombo = new QComboBox(m_serialGroup);
    m_serialPortCombo->setObjectName("serialPortCombo");
    m_serialPortCombo->setEditable(true);
    auto refreshPortsBtn = new QPushButton(IconHelper::refreshIcon(), "Refresh", m_serialGroup);
    connect(refreshPortsBtn, &QPushButton::clicked, this, &SessionDialog::refreshSerialPorts);
    connect(m_serialPortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SessionDialog::onSerialPortSelected);
    portLayout->addWidget(m_serialPortCombo, 1);
    portLayout->addWidget(refreshPortsBtn);

    m_serialDeviceInfoLabel = new QLabel(m_serialGroup);
    m_serialDeviceInfoLabel->setStyleSheet(QString("font-size: 11px; color: %1; padding: 4px 6px; background: %2; border-radius: 4px;")
        .arg(Theme::colors().textMuted, Theme::colors().bgSurface));
    m_serialDeviceInfoLabel->setWordWrap(true);
    m_serialDeviceInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto bindModeLayout = new QVBoxLayout();
    bindModeLayout->setSpacing(4);
    m_serialUsbPathRadio = new QRadioButton("Track by Physical USB Port (survives identical devices with duplicate/generic S/Ns like 0001)", m_serialGroup);
    m_serialUsbPathRadio->setToolTip("Locks to the specific physical USB socket / hub port on your computer. Ideal when using multiple identical adapters (e.g. CP2102, CH340) that share the same generic serial number.");

    m_serialTrackDeviceRadio = new QRadioButton("Track by Chip Serial Number (survives moving unique chip to any USB port)", m_serialGroup);
    m_serialTrackDeviceRadio->setToolTip("Searches for and connects to this physical device by its unique EEPROM serial number even if plugged into different USB ports.");

    m_serialFixedPortRadio = new QRadioButton("Lock to fixed port name (e.g. /dev/ttyUSB0 or COM3)", m_serialGroup);
    m_serialFixedPortRadio->setToolTip("Always connects to the exact port name specified above, ignoring hardware descriptors.");

    if (m_config.serialDeviceMatchMode == "UsbPath") {
        m_serialUsbPathRadio->setChecked(true);
    } else if (m_config.serialDeviceMatchMode == "FixedPort") {
        m_serialFixedPortRadio->setChecked(true);
    } else {
        m_serialTrackDeviceRadio->setChecked(true);
    }
    bindModeLayout->addWidget(m_serialUsbPathRadio);
    bindModeLayout->addWidget(m_serialTrackDeviceRadio);
    bindModeLayout->addWidget(m_serialFixedPortRadio);

    m_serialStrictMatchCheck = new QCheckBox("Restrict connection if exact match is not found (never connect to wrong device)", m_serialGroup);
    m_serialStrictMatchCheck->setToolTip("When enabled, NiceTerm will refuse to connect if the target physical USB port, serial number, or device hardware IDs do not match, preventing accidental connections to unintended hardware.");
    m_serialStrictMatchCheck->setChecked(m_config.serialRequireExactMatch);
    bindModeLayout->addWidget(m_serialStrictMatchCheck);

    m_serialBaudCombo = new QComboBox(m_serialGroup);
    m_serialBaudCombo->setEditable(true);
    m_serialBaudCombo->addItems({"300", "1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"});
    m_serialBaudCombo->setCurrentText(QString::number(m_config.baudRate > 0 ? m_config.baudRate : 115200));

    m_serialDataBitsCombo = new QComboBox(m_serialGroup);
    m_serialDataBitsCombo->addItems({"8", "7", "6", "5"});
    m_serialDataBitsCombo->setCurrentText(QString::number(m_config.dataBits > 0 ? m_config.dataBits : 8));

    m_serialParityCombo = new QComboBox(m_serialGroup);
    m_serialParityCombo->addItems({"None", "Even", "Odd", "Mark", "Space"});
    m_serialParityCombo->setCurrentText(m_config.parity);

    m_serialStopBitsCombo = new QComboBox(m_serialGroup);
    m_serialStopBitsCombo->addItems({"1", "1.5", "2"});
    m_serialStopBitsCombo->setCurrentText(m_config.stopBits);

    m_serialFlowCombo = new QComboBox(m_serialGroup);
    m_serialFlowCombo->addItems({"None", "Hardware", "Software"});
    m_serialFlowCombo->setCurrentText(m_config.flowControl);

    m_serialNewlineTxCombo = new QComboBox(m_serialGroup);
    m_serialNewlineTxCombo->addItems({"CRLF", "CR", "LF"});
    m_serialNewlineTxCombo->setCurrentText(m_config.newlineTx);

    m_serialLocalEchoCheck = new QCheckBox("Local Echo (half-duplex)", m_serialGroup);
    m_serialLocalEchoCheck->setChecked(m_config.localEcho);

    auto lineSignalsLayout = new QHBoxLayout();
    m_serialDtrCheck = new QCheckBox("Assert DTR on connect", m_serialGroup);
    m_serialDtrCheck->setChecked(m_config.dtrOnOpen);
    m_serialRtsCheck = new QCheckBox("Assert RTS on connect", m_serialGroup);
    m_serialRtsCheck->setChecked(m_config.rtsOnOpen);
    lineSignalsLayout->addWidget(m_serialDtrCheck);
    lineSignalsLayout->addWidget(m_serialRtsCheck);

    serialForm->addRow("Serial Port:", portLayout);
    serialForm->addRow("Device Info:", m_serialDeviceInfoLabel);
    serialForm->addRow("Binding Mode:", bindModeLayout);
    serialForm->addRow("Baud Rate:", m_serialBaudCombo);
    serialForm->addRow("Data Bits:", m_serialDataBitsCombo);
    serialForm->addRow("Parity:", m_serialParityCombo);
    serialForm->addRow("Stop Bits:", m_serialStopBitsCombo);
    serialForm->addRow("Flow Control:", m_serialFlowCombo);
    serialForm->addRow("Transmit Newline:", m_serialNewlineTxCombo);
    serialForm->addRow("", m_serialLocalEchoCheck);
    serialForm->addRow("Line Signals:", lineSignalsLayout);

    connLayout->addWidget(m_serialGroup);

    // ================= Local Shell Settings Group =================
    m_localGroup = new QGroupBox("Local Shell Settings", connTab);
    auto localForm = new QFormLayout(m_localGroup);

    m_localShellCombo = new QComboBox(m_localGroup);
    m_localShellCombo->setEditable(true);
    const QStringList shells = LocalBackend::availableShells();
    for (const auto& sh : shells) {
        m_localShellCombo->addItem(sh);
    }
    QString defShell = LocalBackend::defaultShell();
    if (!m_config.localShell.isEmpty()) {
        m_localShellCombo->setCurrentText(m_config.localShell);
    } else {
        m_localShellCombo->setCurrentText(defShell);
    }

    m_localArgsEdit = new QLineEdit(m_config.localShellArgs, m_localGroup);
    m_localArgsEdit->setPlaceholderText("e.g. -l for login shell, or custom args");

    auto workDirLayout = new QHBoxLayout();
    m_localWorkDirEdit = new QLineEdit(m_config.workingDirectory.isEmpty() ? QDir::homePath() : m_config.workingDirectory, m_localGroup);
    m_localWorkDirEdit->setPlaceholderText("Default: User Home Directory");
    auto workDirBrowseBtn = new QPushButton(IconHelper::folderOpenIcon(), "Browse...", m_localGroup);
    connect(workDirBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseWorkingDirectory);
    workDirLayout->addWidget(m_localWorkDirEdit);
    workDirLayout->addWidget(workDirBrowseBtn);

    m_localInitCmdEdit = new QPlainTextEdit(m_config.initialCommand, m_localGroup);
    m_localInitCmdEdit->setPlaceholderText("Optional multi-line commands to run after shell starts (one per line)");
    m_localInitCmdEdit->setFixedHeight(78);

    localForm->addRow("Shell Binary:", m_localShellCombo);
    localForm->addRow("Shell Arguments:", m_localArgsEdit);
    localForm->addRow("Working Directory:", workDirLayout);
    localForm->addRow("Startup Commands:", m_localInitCmdEdit);

    connLayout->addWidget(m_localGroup);

    connLayout->addStretch();
    m_tabWidget->addTab(wrapInScroll(connTab), "Connection");

    // ================= TAB 2: Advanced SSH =================
    m_advTab = new QWidget();
    auto advLayout = new QVBoxLayout(m_advTab);

    auto configGroup = new QGroupBox("OpenSSH Config File && Flags", m_advTab);
    auto configForm = new QFormLayout(configGroup);

    auto cfgFileLayout = new QHBoxLayout();
    m_customConfigFileEdit = new QLineEdit(m_config.customConfigFile, configGroup);
    m_customConfigFileEdit->setPlaceholderText("Default: ~/.ssh/config");
    auto cfgBrowseBtn = new QPushButton(IconHelper::folderOpenIcon(), "Browse...", configGroup);
    connect(cfgBrowseBtn, &QPushButton::clicked, this, &SessionDialog::browseConfigFile);
    auto importCfgBtn = new QPushButton(IconHelper::sshIcon(), "Import Host...", configGroup);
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
    auto sshBinBrowseBtn = new QPushButton(IconHelper::folderOpenIcon(), "Browse...", configGroup);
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

    auto tunnelsGroup = new QGroupBox("Port Forwarding && Tunnels", m_advTab);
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

    auto extraGroup = new QGroupBox("Additional OpenSSH Options (-o)", m_advTab);
    auto extraLayout = new QVBoxLayout(extraGroup);
    m_extraOptionsEdit = new QPlainTextEdit(extraGroup);
    m_extraOptionsEdit->setPlaceholderText("Key=Value directives (one per line)\nExample:\nStrictHostKeyChecking=accept-new\nServerAliveCountMax=3");
    m_extraOptionsEdit->setPlainText(m_config.extraOptions.join("\n"));
    m_extraOptionsEdit->setMaximumHeight(80);
    extraLayout->addWidget(m_extraOptionsEdit);
    advLayout->addWidget(extraGroup);

    // 2FA / TOTP Group
    auto totpGroup = new QGroupBox("Two-Factor Authentication (2FA / OTP)", m_advTab);
    auto totpForm = new QFormLayout(totpGroup);

    m_showGui2FaCheck = new QCheckBox("Prompt for 2FA in NiceTerm dialog (instead of shell text)", totpGroup);
    m_showGui2FaCheck->setChecked(m_config.showGui2FaPrompt);

    m_totpSecretEdit = new QLineEdit(m_config.totpSecret, totpGroup);
    m_totpSecretEdit->setPlaceholderText("Optional Base32 secret (e.g. JBSWY3DPEHPK3PXP)");

    m_autoSubmit2FaCheck = new QCheckBox("Auto-submit generated 2FA code on server prompt", totpGroup);
    m_autoSubmit2FaCheck->setChecked(m_config.autoSubmit2Fa || !m_config.totpSecret.isEmpty());
    connect(m_totpSecretEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (!text.trimmed().isEmpty() && m_autoSubmit2FaCheck) {
            m_autoSubmit2FaCheck->setChecked(true);
        }
    });

    auto testLayout = new QHBoxLayout();
    auto testBtn = new QPushButton(IconHelper::lockIcon(), "Test 2FA Secret", totpGroup);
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
    m_tabWidget->addTab(wrapInScroll(m_advTab), "Advanced SSH");

    // ================= TAB 3: Terminal Appearance =================
    auto termTab = new QWidget();
    auto termLayout = new QVBoxLayout(termTab);
    auto termGroup = new QGroupBox("Terminal Emulation && Font", termTab);
    auto termForm = new QFormLayout(termGroup);

    m_useDefaultFontCheck = new QCheckBox("Use Application Default Font", termGroup);
    termForm->addRow("", m_useDefaultFontCheck);

    m_fontCombo = new QFontComboBox(termGroup);
    m_fontCombo->setFontFilters(QFontComboBox::MonospacedFonts);

    m_fontSizeSpin = new QSpinBox(termGroup);
    m_fontSizeSpin->setRange(6, 48);

    bool isDefaultFont = m_config.fontFamily.isEmpty() ||
                         m_config.fontFamily.compare("monospace", Qt::CaseInsensitive) == 0;
    m_useDefaultFontCheck->setChecked(isDefaultFont);

    if (isDefaultFont) {
        QString defFont = AppConfig::instance().font.terminalFontFamily;
        if (defFont.isEmpty()) defFont = "Monospace";
        m_fontCombo->setCurrentFont(QFont(defFont));
        m_fontSizeSpin->setValue(AppConfig::instance().font.terminalFontSize > 0 ? AppConfig::instance().font.terminalFontSize : 11);
        m_fontCombo->setEnabled(false);
        m_fontSizeSpin->setEnabled(false);
    } else {
        m_fontCombo->setCurrentFont(QFont(m_config.fontFamily));
        m_fontSizeSpin->setValue(m_config.fontSize > 0 ? m_config.fontSize : 11);
    }

    connect(m_useDefaultFontCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_fontCombo->setEnabled(!checked);
        m_fontSizeSpin->setEnabled(!checked);
        if (checked) {
            QString defFont = AppConfig::instance().font.terminalFontFamily;
            if (defFont.isEmpty()) defFont = "Monospace";
            m_fontCombo->setCurrentFont(QFont(defFont));
            m_fontSizeSpin->setValue(AppConfig::instance().font.terminalFontSize > 0 ? AppConfig::instance().font.terminalFontSize : 11);
        }
    });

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
    m_tabWidget->addTab(wrapInScroll(termTab), "Terminal");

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
    auto dirBrowseBtn = new QPushButton(IconHelper::folderOpenIcon(), "Browse...", logGroup);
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
    m_tabWidget->addTab(wrapInScroll(logTab), "Logging");

    mainLayout->addWidget(m_tabWidget);

    onProtocolChanged(m_protocolCombo->currentText());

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

void SessionDialog::onAuthTypeChanged(const QString& authType) {
    if (!m_passwordEdit) return;

    if (authType == "password") {
        m_passwordEdit->setEnabled(true);
        m_passwordEdit->setPlaceholderText("Enter password to save");
    } else if (authType == "interactive" || authType == "keyboard-interactive") {
        m_passwordEdit->setEnabled(true);
        m_passwordEdit->setPlaceholderText("Optional: leave empty to prompt at connection time");
    } else if (authType == "key") {
        m_passwordEdit->setEnabled(true);
        m_passwordEdit->setPlaceholderText("Passphrase for private key (optional)");
    } else if (authType == "agent") {
        m_passwordEdit->setEnabled(false);
        m_passwordEdit->setPlaceholderText("Authentication handled by ssh-agent");
    }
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

void SessionDialog::browseWorkingDirectory() {
    QString current = m_localWorkDirEdit ? m_localWorkDirEdit->text().trimmed() : QDir::homePath();
    QString dir = QFileDialog::getExistingDirectory(this, "Select Working Directory", current);
    if (!dir.isEmpty() && m_localWorkDirEdit) {
        m_localWorkDirEdit->setText(dir);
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
    if (cfg.protocol == "Local") {
        cfg.initialCommand = m_localInitCmdEdit ? m_localInitCmdEdit->toPlainText().trimmed() : "";
    } else {
        cfg.initialCommand = m_initialCommandEdit ? m_initialCommandEdit->text().trimmed() : "";
    }
    cfg.keyPath = m_keyPathEdit->text().trimmed();
    cfg.embeddedKeyId = m_embeddedKeyCombo ? m_embeddedKeyCombo->currentData().toString() : QString();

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

    if (m_useDefaultFontCheck && m_useDefaultFontCheck->isChecked()) {
        cfg.fontFamily = "";
        cfg.fontSize = 0;
    } else {
        cfg.fontFamily = m_fontCombo->currentFont().family();
        cfg.fontSize = m_fontSizeSpin->value();
    }
    cfg.colorScheme = m_schemeCombo->currentText();
    cfg.cursorShape = m_cursorShapeCombo->currentText();
    cfg.cursorBlink = m_cursorBlinkCheck->isChecked();
    cfg.scrollbackLines = m_scrollbackSpin->value();

    cfg.autoLog = m_autoLogCheck->isChecked();
    cfg.logDirectory = m_logDirEdit->text().trimmed();
    cfg.logFileNamePattern = m_logPatternEdit->text().trimmed();
    cfg.logMode = m_logModeCombo->currentText();

    // Serial
    if (m_serialPortCombo) {
        int idx = m_serialPortCombo->currentIndex();
        bool isKnownItem = (idx >= 0 && idx < m_serialPortCombo->count() &&
                            m_serialPortCombo->currentText() == m_serialPortCombo->itemText(idx));

        if (m_serialUsbPathRadio && m_serialUsbPathRadio->isChecked()) {
            cfg.serialDeviceMatchMode = "UsbPath";
        } else if (m_serialTrackDeviceRadio && m_serialTrackDeviceRadio->isChecked()) {
            cfg.serialDeviceMatchMode = "HardwareId";
        } else {
            cfg.serialDeviceMatchMode = "FixedPort";
        }
        if (m_serialStrictMatchCheck) {
            cfg.serialRequireExactMatch = m_serialStrictMatchCheck->isChecked();
        }

        if (isKnownItem) {
            bool isDisconnectedSaved = m_serialPortCombo->itemData(idx, Qt::UserRole + 7).toBool();
            if (isDisconnectedSaved) {
                // Preserved disconnected device: keep all previous hardware identification
                cfg.portName = m_config.portName;
                cfg.serialUsbPath = m_config.serialUsbPath;
                cfg.serialSerialNumber = m_config.serialSerialNumber;
                cfg.serialVendorId = m_config.serialVendorId;
                cfg.serialProductId = m_config.serialProductId;
                cfg.serialDescription = m_config.serialDescription;
                cfg.serialManufacturer = m_config.serialManufacturer;
            } else {
                // Connected port selected from list: store its portName and detected hardware info
                cfg.portName = m_serialPortCombo->itemData(idx).toString();
                cfg.serialUsbPath = m_detectedUsbPath;
                cfg.serialSerialNumber = m_detectedSerialNumber;
                cfg.serialVendorId = m_detectedVendorId;
                cfg.serialProductId = m_detectedProductId;
                cfg.serialDescription = m_detectedDescription;
                cfg.serialManufacturer = m_detectedManufacturer;
            }
        } else {
            // User manually typed a custom port name into the combo box
            cfg.portName = m_serialPortCombo->currentText().trimmed();
            cfg.serialDeviceMatchMode = "FixedPort";
            cfg.serialUsbPath.clear();
            cfg.serialSerialNumber.clear();
            cfg.serialVendorId = 0;
            cfg.serialProductId = 0;
            cfg.serialDescription.clear();
            cfg.serialManufacturer.clear();
        }
    }
    if (m_serialBaudCombo) {
        cfg.baudRate = m_serialBaudCombo->currentText().toInt();
    }
    if (m_serialDataBitsCombo) {
        cfg.dataBits = m_serialDataBitsCombo->currentText().toInt();
    }
    if (m_serialParityCombo) {
        cfg.parity = m_serialParityCombo->currentText();
    }
    if (m_serialStopBitsCombo) {
        cfg.stopBits = m_serialStopBitsCombo->currentText();
    }
    if (m_serialFlowCombo) {
        cfg.flowControl = m_serialFlowCombo->currentText();
    }
    if (m_serialNewlineTxCombo) {
        cfg.newlineTx = m_serialNewlineTxCombo->currentText();
    }
    if (m_serialLocalEchoCheck) {
        cfg.localEcho = m_serialLocalEchoCheck->isChecked();
    }
    if (m_serialDtrCheck) {
        cfg.dtrOnOpen = m_serialDtrCheck->isChecked();
    }
    if (m_serialRtsCheck) {
        cfg.rtsOnOpen = m_serialRtsCheck->isChecked();
    }

    // Local Shell
    if (m_localShellCombo) {
        cfg.localShell = m_localShellCombo->currentText().trimmed();
    }
    if (m_localArgsEdit) {
        cfg.localShellArgs = m_localArgsEdit->text().trimmed();
    }
    if (m_localWorkDirEdit) {
        cfg.workingDirectory = m_localWorkDirEdit->text().trimmed();
    }

    return cfg;
}

void SessionDialog::populateFromConfig(const SessionConfig& cfg) {
    m_config = cfg; // Keep internal config updated

    if (!cfg.name.isEmpty() && m_nameEdit) {
        m_nameEdit->setText(cfg.name);
    }
    if (m_folderEdit) {
        m_folderEdit->setText(cfg.folder);
    }
    if (!cfg.protocol.isEmpty() && m_protocolCombo) {
        m_protocolCombo->setCurrentText(cfg.protocol);
    }
    if (!cfg.host.isEmpty() && m_hostEdit) {
        m_hostEdit->setText(cfg.host);
    }
    if (cfg.port > 0 && m_portSpin) {
        m_portSpin->setValue(cfg.port);
    }
    if (!cfg.username.isEmpty() && m_userEdit) {
        m_userEdit->setText(cfg.username);
    }
    if (!cfg.authType.isEmpty() && m_authCombo) {
        m_authCombo->setCurrentText(cfg.authType);
        onAuthTypeChanged(cfg.authType);
    }
    if (!cfg.keyPath.isEmpty() && m_keyPathEdit) {
        m_keyPathEdit->setText(cfg.keyPath);
    }
    if (!cfg.password.isEmpty() && m_passwordEdit) {
        m_passwordEdit->setText(cfg.password);
    }
    if (m_initialCommandEdit) {
        m_initialCommandEdit->setText(cfg.initialCommand);
    }

    // Proxy & Bastion
    if (m_proxyTypeCombo) {
        int proxyIdx = m_proxyTypeCombo->findData(cfg.proxyType);
        if (proxyIdx >= 0) {
            m_proxyTypeCombo->setCurrentIndex(proxyIdx);
        } else {
            m_proxyTypeCombo->setCurrentIndex(0);
        }
        if (m_proxyJumpEdit) m_proxyJumpEdit->setText(cfg.proxyJump);
        if (m_proxyCommandEdit) m_proxyCommandEdit->setText(cfg.proxyCommand);
        onProxyTypeChanged(m_proxyTypeCombo->currentIndex());
    }

    // Advanced SSH & Config File
    if (m_customConfigFileEdit && !cfg.customConfigFile.isEmpty()) {
        m_customConfigFileEdit->setText(cfg.customConfigFile);
    }
    if (m_sshBinaryEdit && !cfg.sshBinary.isEmpty()) {
        m_sshBinaryEdit->setText(cfg.sshBinary);
    }
    if (m_forwardAgentCheck) m_forwardAgentCheck->setChecked(cfg.forwardAgent);
    if (m_compressionCheck) m_compressionCheck->setChecked(cfg.compression);

    if (m_localForwardEdit) {
        m_localForwardEdit->setText(!cfg.localForwards.isEmpty() ? cfg.localForwards.join(", ") : cfg.localForward);
    }
    if (m_remoteForwardEdit) {
        m_remoteForwardEdit->setText(!cfg.remoteForwards.isEmpty() ? cfg.remoteForwards.join(", ") : cfg.remoteForward);
    }
    if (m_dynamicForwardEdit) {
        m_dynamicForwardEdit->setText(cfg.dynamicForward);
    }

    if (m_extraOptionsEdit && !cfg.extraOptions.isEmpty()) {
        m_extraOptionsEdit->setPlainText(cfg.extraOptions.join('\n'));
    }

    if (m_showGui2FaCheck) m_showGui2FaCheck->setChecked(cfg.showGui2FaPrompt);
    if (m_totpSecretEdit) m_totpSecretEdit->setText(cfg.totpSecret);
    if (m_autoSubmit2FaCheck) m_autoSubmit2FaCheck->setChecked(cfg.autoSubmit2Fa || !cfg.totpSecret.isEmpty());

    // Serial
    m_detectedSerialNumber = cfg.serialSerialNumber;
    m_detectedVendorId = cfg.serialVendorId;
    m_detectedProductId = cfg.serialProductId;
    m_detectedDescription = cfg.serialDescription;
    m_detectedManufacturer = cfg.serialManufacturer;
    m_detectedUsbPath = cfg.serialUsbPath;

    if (cfg.serialDeviceMatchMode == "UsbPath") {
        if (m_serialUsbPathRadio) m_serialUsbPathRadio->setChecked(true);
    } else if (cfg.serialDeviceMatchMode == "FixedPort") {
        if (m_serialFixedPortRadio) m_serialFixedPortRadio->setChecked(true);
    } else {
        if (m_serialTrackDeviceRadio) m_serialTrackDeviceRadio->setChecked(true);
    }
    if (m_serialStrictMatchCheck) {
        m_serialStrictMatchCheck->setChecked(cfg.serialRequireExactMatch);
    }

    if (m_serialBaudCombo && cfg.baudRate > 0) {
        m_serialBaudCombo->setCurrentText(QString::number(cfg.baudRate));
    }
    if (m_serialDataBitsCombo && cfg.dataBits > 0) {
        m_serialDataBitsCombo->setCurrentText(QString::number(cfg.dataBits));
    }
    if (m_serialParityCombo && !cfg.parity.isEmpty()) {
        m_serialParityCombo->setCurrentText(cfg.parity);
    }
    if (m_serialStopBitsCombo && !cfg.stopBits.isEmpty()) {
        m_serialStopBitsCombo->setCurrentText(cfg.stopBits);
    }
    if (m_serialFlowCombo && !cfg.flowControl.isEmpty()) {
        m_serialFlowCombo->setCurrentText(cfg.flowControl);
    }
    if (m_serialNewlineTxCombo && !cfg.newlineTx.isEmpty()) {
        m_serialNewlineTxCombo->setCurrentText(cfg.newlineTx);
    }
    if (m_serialLocalEchoCheck) {
        m_serialLocalEchoCheck->setChecked(cfg.localEcho);
    }
    if (m_serialDtrCheck) {
        m_serialDtrCheck->setChecked(cfg.dtrOnOpen);
    }
    if (m_serialRtsCheck) {
        m_serialRtsCheck->setChecked(cfg.rtsOnOpen);
    }

    refreshSerialPorts();

    // Local Shell
    if (m_localShellCombo) {
        m_localShellCombo->setCurrentText(cfg.localShell.isEmpty() ? LocalBackend::defaultShell() : cfg.localShell);
    }
    if (m_localArgsEdit) {
        m_localArgsEdit->setText(cfg.localShellArgs);
    }
    if (m_localWorkDirEdit) {
        m_localWorkDirEdit->setText(cfg.workingDirectory.isEmpty() ? QDir::homePath() : cfg.workingDirectory);
    }
    if (m_localInitCmdEdit) {
        m_localInitCmdEdit->setPlainText(cfg.initialCommand);
    }

    // Appearance
    if (!cfg.fontFamily.isEmpty() && cfg.fontFamily.compare("monospace", Qt::CaseInsensitive) != 0) {
        if (m_useDefaultFontCheck) m_useDefaultFontCheck->setChecked(false);
        if (m_fontCombo) m_fontCombo->setCurrentFont(QFont(cfg.fontFamily));
        if (m_fontSizeSpin && cfg.fontSize > 0) m_fontSizeSpin->setValue(cfg.fontSize);
    } else {
        if (m_useDefaultFontCheck) m_useDefaultFontCheck->setChecked(true);
    }
    if (m_schemeCombo && !cfg.colorScheme.isEmpty()) {
        m_schemeCombo->setCurrentText(cfg.colorScheme);
    }
    if (m_cursorShapeCombo && !cfg.cursorShape.isEmpty()) {
        m_cursorShapeCombo->setCurrentText(cfg.cursorShape);
    }
    if (m_cursorBlinkCheck) {
        m_cursorBlinkCheck->setChecked(cfg.cursorBlink);
    }
    if (m_scrollbackSpin && cfg.scrollbackLines > 0) {
        m_scrollbackSpin->setValue(cfg.scrollbackLines);
    }

    // Logging
    if (m_autoLogCheck) m_autoLogCheck->setChecked(cfg.autoLog);
    if (m_logDirEdit) m_logDirEdit->setText(cfg.logDirectory);
    if (m_logPatternEdit) m_logPatternEdit->setText(cfg.logFileNamePattern);
    if (m_logModeCombo && !cfg.logMode.isEmpty()) m_logModeCombo->setCurrentText(cfg.logMode);

    onProtocolChanged(cfg.protocol.isEmpty() ? m_protocolCombo->currentText() : cfg.protocol);
}

void SessionDialog::onProtocolChanged(const QString& protocol) {
    bool isSsh = (protocol == "SSH" || protocol == "SFTP");
    bool isSerial = (protocol == "Serial");
    bool isLocal = (protocol == "Local");

    if (m_sshGroup) m_sshGroup->setVisible(isSsh);
    if (m_proxyGroup) m_proxyGroup->setVisible(isSsh);
    if (m_serialGroup) m_serialGroup->setVisible(isSerial);
    if (m_localGroup) m_localGroup->setVisible(isLocal);

    if (m_tabWidget && m_advTab) {
        int advIdx = m_tabWidget->indexOf(m_advTab);
        if (advIdx >= 0) {
            m_tabWidget->setTabEnabled(advIdx, isSsh);
        }
    }

    if (isSerial && m_serialPortCombo && m_serialPortCombo->count() == 0) {
        refreshSerialPorts();
    }
}

void SessionDialog::refreshSerialPorts() {
    if (!m_serialPortCombo) return;
    QString currentData = m_serialPortCombo->currentData().toString();
    QString currentText = m_serialPortCombo->currentText();

    m_serialPortCombo->blockSignals(true);
    m_serialPortCombo->clear();

    const auto ports = SerialBackend::availablePorts();

    // Check if we have a saved serial session configuration
    bool hasSavedSerial = (m_config.protocol == "Serial" &&
                           (!m_config.portName.isEmpty() || m_config.serialVendorId > 0 ||
                            !m_config.serialDescription.isEmpty() || !m_config.serialSerialNumber.isEmpty() ||
                            !m_config.serialUsbPath.isEmpty()));

    int selectIndex = -1;
    bool savedDeviceConnected = false;
    QString resolvedPortName;

    if (hasSavedSerial) {
        SerialResolutionResult res = SerialDeviceResolver::resolvePort(m_config, ports);
        if (res.success) {
            savedDeviceConnected = true;
            resolvedPortName = res.resolvedPortName;
        }
    }

    // 1. If saved device is currently NOT connected, add it as a preserved entry at index 0
    if (hasSavedSerial && !savedDeviceConnected) {
        QString savedPort = m_config.portName.isEmpty() ? "Saved Device" : m_config.portName;
        QString summary = SerialDeviceResolver::formatHardwareSummary(m_config);
        QString label;
        if (!summary.isEmpty()) {
            label = QString("%1 — %2 (Disconnected)").arg(savedPort, summary);
        } else {
            label = QString("%1 (Disconnected)").arg(savedPort);
        }

        QString itemDataPort = m_config.portName.isEmpty() ? "__SAVED_DISCONNECTED__" : m_config.portName;
        m_serialPortCombo->addItem(label, itemDataPort);
        int idx = m_serialPortCombo->count() - 1;
        m_serialPortCombo->setItemData(idx, m_config.serialSerialNumber.trimmed(), Qt::UserRole + 1);
        m_serialPortCombo->setItemData(idx, m_config.serialVendorId, Qt::UserRole + 2);
        m_serialPortCombo->setItemData(idx, m_config.serialProductId, Qt::UserRole + 3);
        m_serialPortCombo->setItemData(idx, m_config.serialDescription.trimmed(), Qt::UserRole + 4);
        m_serialPortCombo->setItemData(idx, m_config.serialManufacturer.trimmed(), Qt::UserRole + 5);
        m_serialPortCombo->setItemData(idx, m_config.serialUsbPath.trimmed(), Qt::UserRole + 6);
        m_serialPortCombo->setItemData(idx, true, Qt::UserRole + 7); // isDisconnectedSavedDevice flag
        m_serialPortCombo->setItemData(idx, false, Qt::UserRole + 8); // isMatchedSavedConnected flag

        selectIndex = idx;
    }

    // 2. Add all currently connected ports
    for (const auto& info : ports) {
        bool isThisSaved = savedDeviceConnected && (info.portName() == resolvedPortName || info.systemLocation() == resolvedPortName);
        QString label = SerialDeviceResolver::formatPortDisplay(info);
        if (isThisSaved) {
            label += " [Saved Device]";
        }
        m_serialPortCombo->addItem(label, info.portName());
        int idx = m_serialPortCombo->count() - 1;
        m_serialPortCombo->setItemData(idx, info.serialNumber().trimmed(), Qt::UserRole + 1);
        m_serialPortCombo->setItemData(idx, info.hasVendorIdentifier() ? info.vendorIdentifier() : 0, Qt::UserRole + 2);
        m_serialPortCombo->setItemData(idx, info.hasProductIdentifier() ? info.productIdentifier() : 0, Qt::UserRole + 3);
        m_serialPortCombo->setItemData(idx, info.description().trimmed(), Qt::UserRole + 4);
        m_serialPortCombo->setItemData(idx, info.manufacturer().trimmed(), Qt::UserRole + 5);
        m_serialPortCombo->setItemData(idx, SerialDeviceResolver::getUsbPathForPort(info.portName()), Qt::UserRole + 6);
        m_serialPortCombo->setItemData(idx, false, Qt::UserRole + 7); // connected
        m_serialPortCombo->setItemData(idx, isThisSaved, Qt::UserRole + 8);

        if (isThisSaved) {
            selectIndex = idx;
        }
    }

    m_serialPortCombo->blockSignals(false);

    // 3. Selection resolution:
    if (!currentData.isEmpty() && m_serialPortCombo->findData(currentData) >= 0) {
        m_serialPortCombo->setCurrentIndex(m_serialPortCombo->findData(currentData));
    } else if (selectIndex >= 0) {
        m_serialPortCombo->setCurrentIndex(selectIndex);
    } else if (m_serialPortCombo->count() > 0) {
        m_serialPortCombo->setCurrentIndex(0);
    }

    onSerialPortSelected(m_serialPortCombo->currentIndex());
}

void SessionDialog::onSerialPortSelected(int index) {
    if (!m_serialPortCombo || index < 0 || index >= m_serialPortCombo->count()) {
        if (m_serialDeviceInfoLabel) {
            m_serialDeviceInfoLabel->setText("No serial device selected or custom port entered.");
        }
        return;
    }

    bool isDisconnectedSaved = m_serialPortCombo->itemData(index, Qt::UserRole + 7).toBool();
    bool isMatchedSavedConnected = m_serialPortCombo->itemData(index, Qt::UserRole + 8).toBool();
    bool hasSavedSerial = (m_config.protocol == "Serial" &&
                           (!m_config.portName.isEmpty() || m_config.serialVendorId > 0 ||
                            !m_config.serialDescription.isEmpty() || !m_config.serialSerialNumber.isEmpty() ||
                            !m_config.serialUsbPath.isEmpty()));

    m_detectedSerialNumber = m_serialPortCombo->itemData(index, Qt::UserRole + 1).toString();
    m_detectedVendorId = m_serialPortCombo->itemData(index, Qt::UserRole + 2).toInt();
    m_detectedProductId = m_serialPortCombo->itemData(index, Qt::UserRole + 3).toInt();
    m_detectedDescription = m_serialPortCombo->itemData(index, Qt::UserRole + 4).toString();
    m_detectedManufacturer = m_serialPortCombo->itemData(index, Qt::UserRole + 5).toString();
    m_detectedUsbPath = m_serialPortCombo->itemData(index, Qt::UserRole + 6).toString();

    // Check if duplicate S/N among currently connected ports
    bool hasDuplicateSn = false;
    if (!m_detectedSerialNumber.isEmpty()) {
        int snCount = 0;
        for (int i = 0; i < m_serialPortCombo->count(); ++i) {
            if (m_serialPortCombo->itemData(i, Qt::UserRole + 1).toString() == m_detectedSerialNumber) {
                snCount++;
            }
        }
        if (snCount > 1) {
            hasDuplicateSn = true;
        }
    }
    bool isGenericSn = SerialDeviceResolver::isGenericSerialNumber(m_detectedSerialNumber);

    if (m_serialDeviceInfoLabel) {
        QStringList lines;

        if (isDisconnectedSaved) {
            lines << "<b>Status:</b> <span style='color:#f59e0b;'>● Saved Device (Currently Disconnected)</span>";
        } else if (isMatchedSavedConnected) {
            lines << "<b>Status:</b> <span style='color:#22c55e;'>● Connected (Matched Saved Session)</span>";
        } else if (hasSavedSerial) {
            lines << "<b>Status:</b> <span style='color:#22c55e;'>● Connected</span>";
        } else {
            lines << "<b>Status:</b> <span style='color:#22c55e;'>● Connected</span>";
        }

        QString name = !m_detectedDescription.isEmpty() ? m_detectedDescription : "USB Serial Device";
        if (!m_detectedManufacturer.isEmpty()) {
            name = QString("%1 (%2)").arg(name, m_detectedManufacturer);
        }
        lines << QString("<b>Device:</b> %1").arg(name);

        QString cleanLoc = SerialDeviceResolver::cleanUsbLocation(m_detectedUsbPath);
        if (!cleanLoc.isEmpty()) {
            lines << QString("<b>Physical USB Port:</b> %1 (<code>%2</code>)").arg(cleanLoc, m_detectedUsbPath);
        }

        QStringList idParts;
        if (m_detectedVendorId > 0 && m_detectedProductId > 0) {
            idParts << QString("<b>VID:PID:</b> %1:%2")
                .arg(m_detectedVendorId, 4, 16, QChar('0')).toUpper()
                .arg(m_detectedProductId, 4, 16, QChar('0')).toUpper();
        }
        if (!m_detectedSerialNumber.isEmpty()) {
            QString snText = QString("<b>S/N:</b> %1").arg(m_detectedSerialNumber);
            if (isGenericSn) {
                snText += " <span style='color:#f59e0b;'>(Generic S/N)</span>";
            }
            idParts << snText;
        }
        if (!idParts.isEmpty()) {
            lines << idParts.join(" &nbsp;|&nbsp; ");
        }

        if (isDisconnectedSaved) {
            lines << "<span style='color:#38bdf8;'>ℹ <b>Saved configuration preserved:</b> Pressing OK will safely keep all hardware bindings (USB socket, serial number, and VID:PID).</span>";
        } else if (isMatchedSavedConnected) {
            lines << "<span style='color:#38bdf8;'>ℹ Active connected device matches saved hardware configuration.</span>";
        } else if (hasSavedSerial) {
            lines << "<span style='color:#f59e0b;'>⚠️ You have selected a different port. Saving will update hardware bindings to this device.</span>";
        } else if (hasDuplicateSn || isGenericSn) {
            lines << "<span style='color:#38bdf8;'>ℹ Non-unique or generic S/N detected. 'Track by Physical USB Port' is recommended.</span>";
        }

        m_serialDeviceInfoLabel->setText(lines.join("<br>"));
    }

    // Auto-select mode recommendation ONLY for a new unsaved session where mode wasn't set yet
    if (m_config.serialDeviceMatchMode.isEmpty()) {
        if (hasDuplicateSn || isGenericSn) {
            if (m_serialUsbPathRadio && !m_serialFixedPortRadio->isChecked()) {
                m_serialUsbPathRadio->setChecked(true);
            }
        } else if (!m_detectedSerialNumber.isEmpty()) {
            if (m_serialTrackDeviceRadio && !m_serialFixedPortRadio->isChecked()) {
                m_serialTrackDeviceRadio->setChecked(true);
            }
        }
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
