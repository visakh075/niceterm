#ifndef NICETERM_SESSIONDIALOG_H
#define NICETERM_SESSIONDIALOG_H

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QRadioButton>
#include <QFontComboBox>
#include <QPlainTextEdit>
#include <QGroupBox>
#include "../core/SessionConfig.h"

namespace NiceTerm {

class SessionDialog : public QDialog {
    Q_OBJECT
public:
    explicit SessionDialog(const SessionConfig& config, QWidget* parent = nullptr);

    SessionConfig sessionConfig() const;
    void populateFromConfig(const SessionConfig& cfg);

private slots:
    void onImportSshConfigClicked();
    void browseKeyFile();
    void browseConfigFile();
    void browseLogDirectory();
    void onProxyTypeChanged(int index);
    void onAuthTypeChanged(const QString& authType);
    void onTestTotpClicked();
    void onProtocolChanged(const QString& protocol);
    void refreshSerialPorts();
    void onSerialPortSelected(int index);
    void browseWorkingDirectory();

private:
    void setupUi();

    SessionConfig m_config;

    // Tabs
    QTabWidget* m_tabWidget = nullptr;
    QWidget* m_advTab = nullptr;

    // General
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_folderEdit = nullptr;
    QComboBox* m_protocolCombo = nullptr;

    // SSH Connection
    QGroupBox* m_sshGroup = nullptr;
    QLineEdit* m_hostEdit = nullptr;
    QSpinBox* m_portSpin = nullptr;
    QLineEdit* m_userEdit = nullptr;
    QComboBox* m_authCombo = nullptr;
    QLineEdit* m_keyPathEdit = nullptr;
    QComboBox* m_embeddedKeyCombo = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QLineEdit* m_initialCommandEdit = nullptr;

    // Proxy & Jump Hosts
    QGroupBox* m_proxyGroup = nullptr;
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyJumpEdit = nullptr;
    QLineEdit* m_proxyCommandEdit = nullptr;
    QWidget* m_proxyJumpWidget = nullptr;
    QWidget* m_proxyCommandWidget = nullptr;

    // Serial Connection
    QGroupBox* m_serialGroup = nullptr;
    QComboBox* m_serialPortCombo = nullptr;
    QLabel* m_serialDeviceInfoLabel = nullptr;
    QRadioButton* m_serialUsbPathRadio = nullptr;
    QRadioButton* m_serialTrackDeviceRadio = nullptr;
    QRadioButton* m_serialFixedPortRadio = nullptr;
    QCheckBox* m_serialStrictMatchCheck = nullptr;
    QString m_detectedUsbPath;
    QString m_detectedSerialNumber;
    int m_detectedVendorId = 0;
    int m_detectedProductId = 0;
    QString m_detectedDescription;
    QString m_detectedManufacturer;
    QComboBox* m_serialBaudCombo = nullptr;
    QComboBox* m_serialDataBitsCombo = nullptr;
    QComboBox* m_serialParityCombo = nullptr;
    QComboBox* m_serialStopBitsCombo = nullptr;
    QComboBox* m_serialFlowCombo = nullptr;
    QComboBox* m_serialNewlineTxCombo = nullptr;
    QCheckBox* m_serialLocalEchoCheck = nullptr;
    QCheckBox* m_serialDtrCheck = nullptr;
    QCheckBox* m_serialRtsCheck = nullptr;

    // Local Shell Connection
    QGroupBox* m_localGroup = nullptr;
    QComboBox* m_localShellCombo = nullptr;
    QLineEdit* m_localArgsEdit = nullptr;
    QLineEdit* m_localWorkDirEdit = nullptr;
    QPlainTextEdit* m_localInitCmdEdit = nullptr;

    // Advanced SSH
    QLineEdit* m_customConfigFileEdit = nullptr;
    QLineEdit* m_sshBinaryEdit = nullptr;
    QCheckBox* m_forwardAgentCheck = nullptr;
    QCheckBox* m_compressionCheck = nullptr;
    QLineEdit* m_localForwardEdit = nullptr;
    QLineEdit* m_remoteForwardEdit = nullptr;
    QLineEdit* m_dynamicForwardEdit = nullptr;
    QPlainTextEdit* m_extraOptionsEdit = nullptr;

    // 2FA / TOTP
    QLineEdit* m_totpSecretEdit = nullptr;
    QCheckBox* m_autoSubmit2FaCheck = nullptr;
    QCheckBox* m_showGui2FaCheck = nullptr;
    QLabel* m_totpPreviewLabel = nullptr;

    // Terminal
    QCheckBox* m_useDefaultFontCheck = nullptr;
    QFontComboBox* m_fontCombo = nullptr;
    QSpinBox* m_fontSizeSpin = nullptr;
    QComboBox* m_schemeCombo = nullptr;
    QComboBox* m_cursorShapeCombo = nullptr;
    QCheckBox* m_cursorBlinkCheck = nullptr;
    QSpinBox* m_scrollbackSpin = nullptr;

    // Logging
    QCheckBox* m_autoLogCheck = nullptr;
    QLineEdit* m_logDirEdit = nullptr;
    QLineEdit* m_logPatternEdit = nullptr;
    QComboBox* m_logModeCombo = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONDIALOG_H
