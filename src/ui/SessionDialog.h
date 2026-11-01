#ifndef NICETERM_SESSIONDIALOG_H
#define NICETERM_SESSIONDIALOG_H

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QFontComboBox>
#include <QPlainTextEdit>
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
    void onTestTotpClicked();

private:
    void setupUi();

    SessionConfig m_config;

    // General
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_folderEdit = nullptr;
    QComboBox* m_protocolCombo = nullptr;

    // SSH Connection
    QLineEdit* m_hostEdit = nullptr;
    QSpinBox* m_portSpin = nullptr;
    QLineEdit* m_userEdit = nullptr;
    QComboBox* m_authCombo = nullptr;
    QLineEdit* m_keyPathEdit = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QLineEdit* m_initialCommandEdit = nullptr;

    // Proxy & Jump Hosts
    QComboBox* m_proxyTypeCombo = nullptr;
    QLineEdit* m_proxyJumpEdit = nullptr;
    QLineEdit* m_proxyCommandEdit = nullptr;
    QWidget* m_proxyJumpWidget = nullptr;
    QWidget* m_proxyCommandWidget = nullptr;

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
