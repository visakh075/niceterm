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

    // Proxy configuration (ProxyJump -J resolved from NiceTerm sessions first, or ProxyCommand)
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        if (!m_proxyJumpResolver) {
            m_proxyJumpResolver = new ProxyJumpResolver(this);
        }
        QString pjErr;
        if (!m_proxyJumpResolver->resolve(m_config, ConfigManager::instance().sessions(),
                                          ConfigManager::instance().filePassphrase(), &pjErr)) {
            emit errorOccurred(pjErr.isEmpty() ? "Failed to resolve ProxyJump session." : pjErr);
            return;
        }
        if (m_proxyJumpResolver->hasTempConfig()) {
            args << "-F" << m_proxyJumpResolver->tempConfigPath();
        } else if (!m_config.customConfigFile.isEmpty()) {
            args << "-F" << m_config.customConfigFile;
        }
        args << "-J" << m_proxyJumpResolver->resolvedJumpArg();
    } else {
        if (m_proxyJumpResolver) m_proxyJumpResolver->cleanup();
        if (!m_config.customConfigFile.isEmpty()) {
            args << "-F" << m_config.customConfigFile;
        }
        if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
            args << "-o" << QString("ProxyCommand=%1").arg(m_config.proxyCommand);
        }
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

    if (m_config.port > 0) {
        args << "-p" << QString::number(m_config.port);
    }

    QString effectiveKeyPassphrase;
    if (!m_config.embeddedKeyId.isEmpty()) {
        EmbeddedKeyConfig embKey = ConfigManager::instance().getEmbeddedKey(m_config.embeddedKeyId);
        if (!embKey.isValid()) {
            emit errorOccurred("Embedded SSH key not found in vault. Please unlock the encrypted session file or select a valid key.");
            return;
        }
        if (!m_keyMaterializer) {
            m_keyMaterializer = new EmbeddedKeyMaterializer(this);
        }
        QString matErr;
        if (!m_keyMaterializer->materialize(embKey, ConfigManager::instance().filePassphrase(), &matErr)) {
            emit errorOccurred(matErr.isEmpty() ? "Failed to materialize embedded SSH key." : matErr);
            return;
        }
        args << "-i" << m_keyMaterializer->tempKeyPath();
        args << "-o" << "IdentitiesOnly=yes";
        effectiveKeyPassphrase = embKey.keyPassphrase;
        embKey.scrubSecrets();
    } else if (!m_config.keyPath.isEmpty()) {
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

    m_muxSshExe = sshExe;
    m_muxTarget = target;
    m_muxBaseArgs.clear();
    if (m_proxyJumpResolver && m_proxyJumpResolver->hasTempConfig()) {
        m_muxBaseArgs << "-F" << m_proxyJumpResolver->tempConfigPath();
    } else if (!m_config.customConfigFile.isEmpty()) {
        m_muxBaseArgs << "-F" << m_config.customConfigFile;
    }
    if (m_config.port > 0 && m_config.port != 22) {
        m_muxBaseArgs << "-p" << QString::number(m_config.port);
    }
#ifndef Q_OS_WIN
    m_muxBaseArgs << "-S" << "/tmp/niceterm_mux_%C";
#endif

    m_activeLocalForwards = m_config.localForwards;
    if (m_activeLocalForwards.isEmpty() && !m_config.localForward.trimmed().isEmpty()) {
        m_activeLocalForwards << m_config.localForward.trimmed();
    }
    m_activeRemoteForwards = m_config.remoteForwards;
    if (m_activeRemoteForwards.isEmpty() && !m_config.remoteForward.trimmed().isEmpty()) {
        m_activeRemoteForwards << m_config.remoteForward.trimmed();
    }
    m_activeDynamicForwards.clear();
    if (!m_config.dynamicForward.trimmed().isEmpty()) {
        m_activeDynamicForwards << m_config.dynamicForward.trimmed();
    }

    QString proxyInfo;
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        proxyInfo = QString(" [via Jump: %1]").arg(m_config.proxyJump);
    } else if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
        proxyInfo = QString(" [via ProxyCommand]");
    }

    m_recentOutputBuffer.clear();

    qInfo().noquote() << QString("[SshBackend] Connecting '%1' (%2) | Mode=%3 | ProxyJump=%4 | Command: %5 %6")
                             .arg(m_config.name,
                                  target,
                                  m_useGlobalConfig ? AppConfig::instance().sshBinaryMode : QStringLiteral("Direct"),
                                  m_proxyJumpResolver && !m_proxyJumpResolver->resolvedJumpArg().isEmpty()
                                      ? m_proxyJumpResolver->resolvedJumpArg()
                                      : QString("(none)"),
                                  sshExe,
                                  args.join(' '));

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
    AppConfig::appendPortableToolsToPath(env);
    QString askpassPath = !m_askpassBinary.isEmpty()
        ? m_askpassBinary
        : (m_useGlobalConfig ? AppConfig::instance().resolveAskpassBinary() : QString());
    if (!askpassPath.isEmpty() && QFileInfo::exists(askpassPath)) {
        env.insert("SSH_ASKPASS", QDir::toNativeSeparators(askpassPath));
        // Force SSH_ASKPASS when saved password or 2FA secret is available
        bool hasSavedCredentials = !m_config.password.isEmpty() || !m_config.totpSecret.isEmpty() || !effectiveKeyPassphrase.isEmpty();
        if (hasSavedCredentials) {
            env.insert("SSH_ASKPASS_REQUIRE", "force");
        }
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
    if (!effectiveKeyPassphrase.isEmpty()) {
        env.insert("NICETERM_KEY_PASSPHRASE", effectiveKeyPassphrase);
    }
    CryptoHelper::secureZero(effectiveKeyPassphrase);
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
        if (m_keyMaterializer) m_keyMaterializer->cleanup();
        if (m_proxyJumpResolver) m_proxyJumpResolver->cleanup();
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
    if (m_keyMaterializer) {
        m_keyMaterializer->cleanup();
    }
    if (m_proxyJumpResolver) {
        m_proxyJumpResolver->cleanup();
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
        if (!m_authTimer.isValid() || m_authTimer.elapsed() < 30000) {
            const QString clean = SessionLogger::stripAnsiCodes(QString::fromUtf8(data));
            if (!clean.isEmpty()) {
                m_recentOutputBuffer.append(clean);
                if (m_recentOutputBuffer.size() > 4096) {
                    m_recentOutputBuffer = m_recentOutputBuffer.right(4096);
                }
            }
        }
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
    if (m_keyMaterializer) {
        m_keyMaterializer->cleanup();
    }
    if (m_proxyJumpResolver) {
        m_proxyJumpResolver->cleanup();
    }
    if (exitCode != 0 && !m_recentOutputBuffer.trimmed().isEmpty()) {
        qWarning().noquote() << QString("[SshBackend] Failure details for '%1': %2")
                                    .arg(m_config.name, m_recentOutputBuffer.trimmed());
    }
    m_recentOutputBuffer.clear();
    qInfo().noquote() << QString("[SshBackend] Disconnected '%1' (exit code %2)").arg(m_config.name).arg(exitCode);
    emit disconnected(QString("SSH process exited (code %1)").arg(exitCode));
}

void SshBackend::onPtyError(const QString& error) {
    qWarning().noquote() << QString("[SshBackend] Error on '%1': %2").arg(m_config.name, error);
    emit errorOccurred("SSH Process Error: " + error);
}

bool SshBackend::supportsMuxForwarding() const {
#ifdef Q_OS_WIN
    return false;
#else
    return isConnected() && !m_muxSshExe.isEmpty() && !m_muxTarget.isEmpty();
#endif
}

bool SshBackend::addPortForward(const QString& type, const QString& spec, QString* errorOut) {
    QString cleanSpec = spec.trimmed();
    QString cleanType = type.trimmed().toUpper();
    if (cleanSpec.isEmpty() || (cleanType != "L" && cleanType != "R" && cleanType != "D")) {
        if (errorOut) *errorOut = "Invalid port forward specification.";
        return false;
    }
    if (!supportsMuxForwarding()) {
        if (errorOut) *errorOut = "Live mux port forwarding requires an active SSH connection on Linux/macOS.";
        return false;
    }

    QStringList cmdArgs = m_muxBaseArgs;
    cmdArgs << "-O" << "forward" << ("-" + cleanType) << cleanSpec << m_muxTarget;

    QProcess proc;
    proc.start(m_muxSshExe, cmdArgs);
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        if (errorOut) *errorOut = "Timed out waiting for SSH ControlMaster.";
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (err.isEmpty()) err = QString("ssh -O forward exited with code %1").arg(proc.exitCode());
        if (errorOut) *errorOut = err;
        qWarning().noquote() << QString("[SshBackend] Failed to add -%1 %2: %3").arg(cleanType, cleanSpec, err);
        return false;
    }

    if (cleanType == "L" && !m_activeLocalForwards.contains(cleanSpec)) m_activeLocalForwards.append(cleanSpec);
    else if (cleanType == "R" && !m_activeRemoteForwards.contains(cleanSpec)) m_activeRemoteForwards.append(cleanSpec);
    else if (cleanType == "D" && !m_activeDynamicForwards.contains(cleanSpec)) m_activeDynamicForwards.append(cleanSpec);

    qInfo().noquote() << QString("[SshBackend] Added live -%1 %2 on '%3'").arg(cleanType, cleanSpec, m_config.name);
    return true;
}

bool SshBackend::cancelPortForward(const QString& type, const QString& spec, QString* errorOut) {
    QString cleanSpec = spec.trimmed();
    QString cleanType = type.trimmed().toUpper();
    if (cleanSpec.isEmpty() || (cleanType != "L" && cleanType != "R" && cleanType != "D")) {
        if (errorOut) *errorOut = "Invalid port forward specification.";
        return false;
    }
    if (!supportsMuxForwarding()) {
        if (errorOut) *errorOut = "Live mux port forwarding requires an active SSH connection on Linux/macOS.";
        return false;
    }

    QStringList cmdArgs = m_muxBaseArgs;
    cmdArgs << "-O" << "cancel" << ("-" + cleanType) << cleanSpec << m_muxTarget;

    QProcess proc;
    proc.start(m_muxSshExe, cmdArgs);
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        if (errorOut) *errorOut = "Timed out waiting for SSH ControlMaster.";
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (err.isEmpty()) err = QString("ssh -O cancel exited with code %1").arg(proc.exitCode());
        if (errorOut) *errorOut = err;
        qWarning().noquote() << QString("[SshBackend] Failed to cancel -%1 %2: %3").arg(cleanType, cleanSpec, err);
        return false;
    }

    if (cleanType == "L") m_activeLocalForwards.removeAll(cleanSpec);
    else if (cleanType == "R") m_activeRemoteForwards.removeAll(cleanSpec);
    else if (cleanType == "D") m_activeDynamicForwards.removeAll(cleanSpec);

    qInfo().noquote() << QString("[SshBackend] Cancelled live -%1 %2 on '%3'").arg(cleanType, cleanSpec, m_config.name);
    return true;
}

} // namespace NiceTerm

