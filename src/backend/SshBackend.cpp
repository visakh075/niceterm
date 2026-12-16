#include "SshBackend.h"
#include "SshConfigParser.h"
#include "../logging/SessionLogger.h"
#include "../core/AppConfig.h"
#include "../core/ConfigManager.h"
#include <QFileInfo>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>

namespace NiceTerm {

SshBackend::SshBackend(QObject* parent) : ITerminalBackend(parent) {
    m_pty = new PtyProcess(this);
    connect(m_pty, &PtyProcess::readyRead, this, &SshBackend::onPtyReadyRead);
    connect(m_pty, &PtyProcess::finished, this, &SshBackend::onPtyFinished);
    connect(m_pty, &PtyProcess::errorOccurred, this, &SshBackend::onPtyError);
}

SshBackend::~SshBackend() {
    disconnectSession();
}

void SshBackend::connectSession(const SessionConfig& config) {
    m_config = config;

    if (m_pty->isRunning()) {
        m_pty->terminate();
    }

    // Resolve SSH client executable (System OpenSSH has 1st priority, or user/session selection)
    QString sshExe = m_useGlobalConfig
        ? AppConfig::instance().resolveSshBinary(m_config.sshBinary)
        : (m_config.sshBinary.isEmpty() ? QStringLiteral("ssh") : m_config.sshBinary);

    QStringList args;
    args << "-tt"; // Force pseudo-terminal allocation

    // Custom SSH config file (-F)
    if (!m_config.customConfigFile.isEmpty()) {
        args << "-F" << m_config.customConfigFile;
    }

    // Proxy configuration (ProxyJump -J, or ProxyCommand -o ProxyCommand=...)
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        args << "-J" << m_config.proxyJump;
    } else if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
        args << "-o" << QString("ProxyCommand=%1").arg(m_config.proxyCommand);
    }

    // Agent Forwarding (-A)
    if (m_config.forwardAgent) {
        args << "-A";
    }

    // Compression (-C)
    if (m_config.compression) {
        args << "-C";
    }

    // Keepalive ping interval
    if (m_config.keepaliveInterval > 0) {
        args << "-o" << QString("ServerAliveInterval=%1").arg(m_config.keepaliveInterval);
    }

    // Port Forwarding (supports multiple -L and -R flags)
    QStringList rawLfs = m_config.localForwards;
    if (rawLfs.isEmpty() && !m_config.localForward.isEmpty()) {
        rawLfs.append(m_config.localForward);
    }
    for (const QString& item : rawLfs) {
        auto parsed = SshConfigParser::parseForwardList(item);
        for (const QString& lf : parsed) {
            args << "-L" << lf;
        }
    }

    QStringList rawRfs = m_config.remoteForwards;
    if (rawRfs.isEmpty() && !m_config.remoteForward.isEmpty()) {
        rawRfs.append(m_config.remoteForward);
    }
    for (const QString& item : rawRfs) {
        auto parsed = SshConfigParser::parseForwardList(item);
        for (const QString& rf : parsed) {
            args << "-R" << rf;
        }
    }

    if (!m_config.dynamicForward.isEmpty()) {
        args << "-D" << m_config.dynamicForward;
    }

    // Arbitrary extra -o options
    for (const QString& opt : m_config.extraOptions) {
        QString trimmed = opt.trimmed();
        if (!trimmed.isEmpty()) {
            args << "-o" << trimmed;
        }
    }

    if (m_config.port > 0 && m_config.port != 22) {
        args << "-p" << QString::number(m_config.port);
    }
    if (!m_config.keyPath.isEmpty()) {
        args << "-i" << m_config.keyPath;
    }

    // Authentication method preferences (ensure keyboard-interactive and password auth are permitted)
    args << "-o" << "KbdInteractiveAuthentication=yes";
    args << "-o" << "ChallengeResponseAuthentication=yes";

    if (m_config.authType == "password") {
        args << "-o" << "PreferredAuthentications=password,keyboard-interactive,publickey";
        args << "-o" << "PasswordAuthentication=yes";
        args << "-o" << "PubkeyAuthentication=yes";
    } else if (m_config.authType == "key") {
        args << "-o" << "PreferredAuthentications=publickey,keyboard-interactive,password";
        args << "-o" << "PubkeyAuthentication=yes";
    } else if (m_config.authType == "agent") {
        args << "-o" << "PreferredAuthentications=publickey";
        args << "-o" << "PubkeyAuthentication=yes";
    } else { // "interactive", "keyboard-interactive", or default
        args << "-o" << "PreferredAuthentications=keyboard-interactive,password,publickey";
        args << "-o" << "PasswordAuthentication=yes";
        args << "-o" << "PubkeyAuthentication=yes";
    }
    args << "-o" << "NumberOfPasswordPrompts=3";

#ifndef Q_OS_WIN
    // Enable connection multiplexing so SFTP and secondary sessions reuse this authenticated master connection
    args << "-o" << "ControlMaster=auto";
    args << "-o" << "ControlPath=/tmp/niceterm_mux_%C";
    args << "-o" << "ControlPersist=10m";
#endif

    // Destination: [user@]host
    QString target = m_config.host;
    if (!m_config.username.isEmpty()) {
        target = m_config.username + "@" + m_config.host;
    }

    // Request pseudo-terminal allocation (-t) when executing remote command/shell interactively
    if (!m_config.initialCommand.trimmed().isEmpty()) {
        args << "-t";
    }

    args << target;

    // Remote startup command / shell
    if (!m_config.initialCommand.trimmed().isEmpty()) {
        args << m_config.initialCommand.trimmed();
    }

    QString proxyInfo;
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        proxyInfo = QString(" [via Jump: %1]").arg(m_config.proxyJump);
    } else if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
        proxyInfo = QString(" [via ProxyCommand]");
    }

    QString cmdInfo;
    if (!m_config.initialCommand.trimmed().isEmpty()) {
        cmdInfo = QString(" [Command: %1]").arg(m_config.initialCommand.trimmed());
    }

    emit dataReceived(QString("Connecting to %1 on port %2%3%4...\r\n").arg(target).arg(m_config.port).arg(proxyInfo).arg(cmdInfo).toUtf8());

    // Sync password and TOTP secret from ConfigManager if not yet populated in m_config
    if (m_useGlobalConfig && (m_config.password.isEmpty() || m_config.totpSecret.isEmpty())) {
        auto& cfgMgr = ConfigManager::instance();
        if (!m_config.id.isEmpty() && cfgMgr.hasSession(m_config.id)) {
            auto s = cfgMgr.getSession(m_config.id);
            if (m_config.password.isEmpty()) m_config.password = s.password;
            if (m_config.totpSecret.isEmpty()) m_config.totpSecret = s.totpSecret;
        } else {
            for (const auto& s : cfgMgr.sessions()) {
                if (s.host == m_config.host && (m_config.username.isEmpty() || s.username == m_config.username)) {
                    if (m_config.password.isEmpty() && !s.password.isEmpty()) m_config.password = s.password;
                    if (m_config.totpSecret.isEmpty() && !s.totpSecret.isEmpty()) m_config.totpSecret = s.totpSecret;
                    break;
                }
            }
        }
    }

    // Configure SSH_ASKPASS environment so OpenSSH routes password & 2FA prompts into NiceTerm
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString askpassPath = !m_askpassBinary.isEmpty()
        ? m_askpassBinary
        : (m_useGlobalConfig ? AppConfig::instance().resolveAskpassBinary() : QString());
    if (!askpassPath.isEmpty()) {
        env.insert("SSH_ASKPASS", askpassPath);
    }

    // Force SSH_ASKPASS when saved password or 2FA secret is available
    bool hasSavedCredentials = !m_config.password.isEmpty() || !m_config.totpSecret.isEmpty();
    if (hasSavedCredentials) {
        env.insert("SSH_ASKPASS_REQUIRE", "force");
    }
    env.insert("NICETERM_SSH_HOST", m_config.host);
    env.insert("NICETERM_SSH_USER", m_config.username);
    env.insert("NICETERM_SSH_PORT", QString::number(m_config.port > 0 ? m_config.port : 22));
    if (!m_config.id.isEmpty()) {
        env.insert("NICETERM_SESSION_ID", m_config.id);
    }
    if (!m_config.password.isEmpty()) {
        env.insert("NICETERM_SSH_PASSWORD", m_config.password);
    }
    if (!env.contains("TERM") || env.value("TERM").isEmpty()) {
        env.insert("TERM", "xterm-256color");
    }
    env.insert("COLORTERM", "truecolor");
    if (!m_config.totpSecret.isEmpty()) {
        env.insert("NICETERM_TOTP_SECRET", m_config.totpSecret);
        env.insert("NICETERM_AUTO_2FA", "1");
    }
    if (m_useGlobalConfig) {
        env.insert("NICETERM_THEME", AppConfig::instance().theme);
        if (!AppConfig::instance().sessionConfigPath.isEmpty()) {
            env.insert("NICETERM_SESSION_CONFIG", AppConfig::instance().sessionConfigPath);
        }
        QString filePass = ConfigManager::instance().filePassphrase();
        if (!filePass.isEmpty()) {
            env.insert("NICETERM_FILE_PASSPHRASE", filePass);
        }
    }
    m_pty->setProcessEnvironment(env);

    if (!m_pty->start(sshExe, args, m_rows, m_cols)) {
        emit errorOccurred("Failed to launch SSH client (" + sshExe + ")");
        return;
    }

    m_connected = true;
    m_authTimer.restart();
    m_lastTwoFaMs = -15000;
    m_lastPassMs = -5000;
    emit connected();
}

void SshBackend::disconnectSession() {
    if (m_pty && m_pty->isRunning()) {
        m_pty->terminate();
    }
    if (m_connected) {
        m_connected = false;
        emit disconnected("Session terminated.");
    }
}

void SshBackend::writeData(const QByteArray& data) {
    if (m_pty && m_pty->isRunning()) {
        m_pty->write(data);
    }
}

void SshBackend::resizePty(int rows, int cols) {
    m_rows = rows;
    m_cols = cols;
    if (m_pty) {
        m_pty->resize(rows, cols);
    }
}

bool SshBackend::isConnected() const {
    return m_connected && m_pty && m_pty->isRunning();
}

QString SshBackend::statusString() const {
    if (!m_connected) return "Disconnected";
    return QString("SSH %1:%2").arg(m_config.host).arg(m_config.port);
}

void SshBackend::onPtyReadyRead(const QByteArray& data) {
    if (!data.isEmpty()) {
        emit dataReceived(data);
        checkAuthPrompt(QString::fromUtf8(data));
    }
}

void SshBackend::checkAuthPrompt(const QString& text) {
    if (m_authTimer.isValid() && m_authTimer.elapsed() > 30000) {
        return;
    }

    const QString clean = SessionLogger::stripAnsiCodes(text).trimmed();
    if (clean.isEmpty()) return;

    static const QRegularExpression twoFaRegex(
        "(?:verification[\\s_-]*code|one[\\s-]*time[\\s_-]*(?:code|password|passcode)|onetime|otp(?:[\\s_-]*code)?|totp|2fa|two[\\s-]*factor|duo[\\s\\w]*passcode|enter[\\s\\w]*code|challenge[\\s_-]*code|security[\\s_-]*code)[^\\r\\n]*[:?]\\s*$",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression passRegex(
        "(?:(?:password|passphrase)(?:\\s+for\\s+[^:\\r\\n]+)?|[^:\\r\\n]*'s\\s+password)\\s*:\\s*$",
        QRegularExpression::CaseInsensitiveOption);

    const qint64 elapsed = m_authTimer.isValid() ? m_authTimer.elapsed() : 0;

    auto match2Fa = twoFaRegex.match(clean);
    if (match2Fa.hasMatch() && (elapsed - m_lastTwoFaMs >= 15000)) {
        m_lastTwoFaMs = elapsed;
        emit authPromptDetected(match2Fa.captured(0).trimmed(), true);
        return;
    }

    auto matchPass = passRegex.match(clean);
    if (matchPass.hasMatch() && (elapsed - m_lastPassMs >= 5000)) {
        m_lastPassMs = elapsed;
        emit authPromptDetected(matchPass.captured(0).trimmed(), false);
        return;
    }
}

void SshBackend::onPtyFinished(int exitCode) {
    m_connected = false;
    emit disconnected(QString("SSH process exited (code %1)").arg(exitCode));
}

void SshBackend::onPtyError(const QString& error) {
    emit errorOccurred("SSH Process Error: " + error);
}

} // namespace NiceTerm

