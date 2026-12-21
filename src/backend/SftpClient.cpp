#include "SftpClient.h"
#include "../core/AppConfig.h"
#include "../core/ConfigManager.h"
#include <QRegularExpression>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QDebug>
#include <algorithm>
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
#ifdef Q_OS_MACOS
#include <util.h>
#else
#include <pty.h>
#endif
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif

namespace NiceTerm {

QString SftpFileInfo::formattedSize() const {
    if (isDirectory) {
        return QString("-");
    }
    return SftpClient::formatBytes(size);
}

QString TransferProgress::formattedSpeed() const {
    if (speedBytesPerSec < 1024.0) {
        return QString("%1 B/s").arg(qRound(speedBytesPerSec));
    }
    double kb = speedBytesPerSec / 1024.0;
    if (kb < 1024.0) {
        return QString("%1 KB/s").arg(kb, 0, 'f', 1);
    }
    double mb = kb / 1024.0;
    if (mb < 1024.0) {
        return QString("%1 MB/s").arg(mb, 0, 'f', 2);
    }
    double gb = mb / 1024.0;
    return QString("%1 GB/s").arg(gb, 0, 'f', 2);
}

QString TransferProgress::formattedEta() const {
    if (etaSeconds <= 0) return "--:--";
    int h = etaSeconds / 3600;
    int m = (etaSeconds % 3600) / 60;
    int s = etaSeconds % 60;
    if (h > 0) {
        return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    }
    return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
}

QString TransferProgress::formattedSummary() const {
    QString action = isUpload ? "Uploading" : "Downloading";
    QString sizeStr = totalBytes > 0
        ? QString("%1 / %2 (%3%)").arg(SftpClient::formatBytes(bytesTransferred), SftpClient::formatBytes(totalBytes)).arg(percent)
        : SftpClient::formatBytes(bytesTransferred);

    if (queueTotal > 1) {
        return QString("(%1/%2) %3 %4: %5 — %6 (ETA: %7)")
            .arg(queueIndex).arg(queueTotal)
            .arg(action, fileName, sizeStr, formattedSpeed(), formattedEta());
    }
    return QString("%1 %2: %3 — %4 (ETA: %5)")
        .arg(action, fileName, sizeStr, formattedSpeed(), formattedEta());
}

QString SftpClient::formatBytes(qint64 bytes) {
    if (bytes < 1024) {
        return QString("%1 B").arg(bytes);
    }
    double kb = bytes / 1024.0;
    if (kb < 1024.0) {
        return QString("%1 KB").arg(kb, 0, 'f', 1);
    }
    double mb = kb / 1024.0;
    if (mb < 1024.0) {
        return QString("%1 MB").arg(mb, 0, 'f', 1);
    }
    double gb = mb / 1024.0;
    return QString("%1 GB").arg(gb, 0, 'f', 2);
}

QString SftpClient::cleanRemotePath(const QString& basePath, const QString& subPath) {
    QString sub = subPath.trimmed();
    if (sub.isEmpty() || sub == ".") {
        return basePath;
    }
    if (sub.startsWith("/") || sub.startsWith("~")) {
        return sub;
    }
    if (sub == "..") {
        if (basePath == "/" || basePath.isEmpty() || basePath == ".") {
            return "/";
        }
        QString trimmedBase = basePath;
        while (trimmedBase.endsWith('/') && trimmedBase.length() > 1) {
            trimmedBase.chop(1);
        }
        int lastSlash = trimmedBase.lastIndexOf('/');
        if (lastSlash <= 0) {
            return "/";
        }
        return trimmedBase.left(lastSlash);
    }

    QString combined = basePath;
    if (!combined.endsWith('/')) {
        combined += '/';
    }
    combined += sub;
    while (combined.contains("//")) {
        combined.replace("//", "/");
    }
    return combined;
}

QString SftpClient::escapeSftpPath(const QString& path) {
    QString res = path;
    res.replace('\\', "\\\\");
    res.replace('"', "\\\"");
    return "\"" + res + "\"";
}

QList<SftpFileInfo> SftpClient::parseLsOutput(const QString& output) {
    QList<SftpFileInfo> result;
    static QRegularExpression re(R"(^([d\-lcbps][rwxstST\-]{9}[.+@]?)\s+(?:\S+)\s+(\S+)\s+(\S+)\s+(\d+)\s+([A-Za-z]{3}\s+\d+\s+[\d:]+|\d{4}-\d{2}-\d{2}\s+[\d:]+)\s+(.+)$)");

    const QStringList lines = output.split('\n');
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith("sftp>") || trimmed.startsWith("Remote working") || trimmed.startsWith("Attached to")) {
            continue;
        }

        auto match = re.match(trimmed);
        if (match.hasMatch()) {
            SftpFileInfo info;
            info.permissions = match.captured(1);
            info.owner = match.captured(2);
            info.group = match.captured(3);
            info.size = match.captured(4).toLongLong();
            info.modifiedStr = match.captured(5);
            QString rawName = match.captured(6);

            info.isDirectory = info.permissions.startsWith('d');
            info.isSymlink = info.permissions.startsWith('l');

            if (info.isSymlink && rawName.contains(" -> ")) {
                auto parts = rawName.split(" -> ");
                info.name = parts.first().trimmed();
                info.target = parts.last().trimmed();
            } else {
                info.name = rawName.trimmed();
            }

            if (info.name == "." || info.name == "..") {
                continue;
            }

            result.append(info);
        } else {
            QStringList parts = trimmed.split(QRegularExpression("\\s+"));
            if (parts.size() >= 5 && (trimmed[0] == '-' || trimmed[0] == 'd' || trimmed[0] == 'l' || trimmed[0] == 'c' || trimmed[0] == 'b')) {
                SftpFileInfo info;
                info.permissions = parts[0];
                info.isDirectory = (parts[0][0] == 'd');
                info.isSymlink = (parts[0][0] == 'l');

                int sizeIdx = -1;
                for (int i = 2; i < parts.size() - 2; ++i) {
                    bool ok = false;
                    qint64 s = parts[i].toLongLong(&ok);
                    if (ok && s >= 0) {
                        sizeIdx = i;
                        info.size = s;
                        break;
                    }
                }

                if (sizeIdx > 0 && sizeIdx + 2 < parts.size()) {
                    info.owner = (parts[1] == "?") ? (parts.size() > 2 ? parts[2] : "") : parts[1];
                    info.modifiedStr = parts.mid(sizeIdx + 1, 2).join(" ");
                    QString rawName = parts.mid(sizeIdx + 3).join(" ");
                    if (info.isSymlink && rawName.contains(" -> ")) {
                        auto p = rawName.split(" -> ");
                        info.name = p.first().trimmed();
                        info.target = p.last().trimmed();
                    } else {
                        info.name = rawName.trimmed();
                    }
                } else {
                    info.name = parts.last();
                }

                if (info.name != "." && info.name != ".." && !info.name.isEmpty()) {
                    result.append(info);
                }
            }
        }
    }

    std::sort(result.begin(), result.end(), [](const SftpFileInfo& a, const SftpFileInfo& b) {
        if (a.isDirectory != b.isDirectory) {
            return a.isDirectory;
        }
        return a.name.localeAwareCompare(b.name) < 0;
    });

    return result;
}

SftpClient::ActiveTransferWorker::~ActiveTransferWorker() {
    if (ptyNotifier) {
        ptyNotifier->setEnabled(false);
        ptyNotifier->deleteLater();
        ptyNotifier = nullptr;
    }
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
    if (ptyMasterFd >= 0) {
        ::close(ptyMasterFd);
        ptyMasterFd = -1;
    }
#endif
}

bool SftpClient::parseSftpProgressLine(const QString& line, int& outPercent, qint64& outBytes,
                                       double& outSpeedBytesPerSec, int& outEtaSeconds) {
    static const QRegularExpression ansiRe(QStringLiteral(R"(\x1B\[[0-9;?]*[ -/]*[@-~])"));
    QString clean = line;
    clean.remove(ansiRe);
    clean = clean.trimmed();
    if (clean.isEmpty()) return false;

    static const QRegularExpression progRe(QStringLiteral(
        R"((\d{1,3})%\s+(\d+(?:\.\d+)?)\s*([KMGT]?i?B|[KMGT])?\s+(\d+(?:\.\d+)?)\s*([KMGT]?i?B|[KMGT])?/s\s+(?:(?:(\d+):)?(\d{1,2}):(\d{2})(\s+ETA)?|--:--\s+ETA|-\s*stalled\s*-))"),
        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = progRe.match(clean);
    if (!m.hasMatch()) return false;

    auto unitMult = [](const QString& u) -> double {
        QString upper = u.trimmed().toUpper();
        if (upper.startsWith('K')) return 1024.0;
        if (upper.startsWith('M')) return 1024.0 * 1024.0;
        if (upper.startsWith('G')) return 1024.0 * 1024.0 * 1024.0;
        if (upper.startsWith('T')) return 1024.0 * 1024.0 * 1024.0 * 1024.0;
        return 1.0;
    };

    bool okPct = false, okBytes = false, okSpeed = false;
    int pct = m.captured(1).toInt(&okPct);
    double bytesVal = m.captured(2).toDouble(&okBytes);
    double speedVal = m.captured(4).toDouble(&okSpeed);
    if (!okPct || !okBytes || !okSpeed) return false;

    outPercent = qBound(0, pct, 100);
    outBytes = static_cast<qint64>(bytesVal * unitMult(m.captured(3)));
    outSpeedBytesPerSec = speedVal * unitMult(m.captured(5));

    outEtaSeconds = 0;
    if (!m.captured(9).isEmpty()) { // Explicit "ETA" suffix
        int h = m.captured(6).isEmpty() ? 0 : m.captured(6).toInt();
        int min = m.captured(7).toInt();
        int sec = m.captured(8).toInt();
        outEtaSeconds = h * 3600 + min * 60 + sec;
    }
    return true;
}

SftpClient::SftpClient(QObject* parent) : QObject(parent) {
    m_browseProcess = new QProcess(this);
    connect(m_browseProcess, &QProcess::readyReadStandardOutput, this, &SftpClient::onBrowseProcessReadyRead);
    connect(m_browseProcess, &QProcess::readyReadStandardError, this, &SftpClient::onBrowseProcessReadyRead);
    connect(m_browseProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SftpClient::onBrowseProcessFinished);

    m_progressTimer = new QTimer(this);
    m_progressTimer->setInterval(150);
    connect(m_progressTimer, &QTimer::timeout, this, &SftpClient::onProgressTick);
}

SftpClient::~SftpClient() {
    cancelCurrentOperation();
}

void SftpClient::setConfig(const SessionConfig& config) {
    m_config = config;
}

void SftpClient::setMaxConcurrentTransfers(int count) {
    m_maxConcurrentTransfers = qBound(1, count, 8);
    if (!m_isPaused) {
        dispatchTransferWorkers();
    }
}

void SftpClient::cancelCurrentOperation() {
    if (m_progressTimer && m_progressTimer->isActive()) {
        m_progressTimer->stop();
    }
    m_transferQueue.clear();
    m_failedTasks.clear();
    m_isPaused = false;
    m_totalTasksInBatch = 0;
    m_completedTasksInBatch = 0;

    auto workers = m_activeWorkers;
    m_activeWorkers.clear();
    for (ActiveTransferWorker* w : workers) {
        if (w->process) {
            w->process->disconnect(this);
            if (w->process->state() != QProcess::NotRunning) {
                w->process->kill();
                w->process->waitForFinished(500);
            }
            w->process->deleteLater();
        }
        delete w;
    }

    if (m_browseProcess && m_browseProcess->state() != QProcess::NotRunning) {
        m_browseProcess->kill();
        m_browseProcess->waitForFinished(1000);
    }
    m_isBrowsing = false;
    m_onBrowseComplete = nullptr;
}

QProcess* SftpClient::launchSftpBatch(const QStringList& commands, QString& outError, QObject* processParent,
                                    int* outPtyMasterFd) {
    if (m_config.password.isEmpty() || m_config.totpSecret.isEmpty()) {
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

    QString sftpExe = AppConfig::instance().resolveSftpBinary(m_config.sshBinary);

    QStringList args;
    args << "-o" << "BatchMode=no";
#ifndef Q_OS_WIN
    args << "-o" << "ControlMaster=auto";
    args << "-o" << "ControlPath=/tmp/niceterm_mux_%C";
    args << "-o" << "ControlPersist=10m";
#endif
    args << "-b" << "-";

    if (m_config.port > 0) {
        args << "-P" << QString::number(m_config.port);
    }
    QString effectiveKeyPassphrase;
    if (!m_config.embeddedKeyId.isEmpty()) {
        EmbeddedKeyConfig embKey = ConfigManager::instance().getEmbeddedKey(m_config.embeddedKeyId);
        if (embKey.isValid()) {
            if (!m_keyMaterializer) {
                m_keyMaterializer = new EmbeddedKeyMaterializer(this);
            }
            if (m_keyMaterializer->materialize(embKey, ConfigManager::instance().filePassphrase())) {
                args << "-i" << m_keyMaterializer->tempKeyPath();
                args << "-o" << "IdentitiesOnly=yes";
                effectiveKeyPassphrase = embKey.keyPassphrase;
            }
            embKey.scrubSecrets();
        }
    } else if (!m_config.keyPath.isEmpty()) {
        args << "-i" << m_config.keyPath;
    }
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        if (!m_proxyJumpResolver) {
            m_proxyJumpResolver = new ProxyJumpResolver(this);
        }
        QString pjErr;
        if (m_proxyJumpResolver->resolve(m_config, ConfigManager::instance().sessions(),
                                         ConfigManager::instance().filePassphrase(), &pjErr)) {
            if (m_proxyJumpResolver->hasTempConfig()) {
                args << "-F" << m_proxyJumpResolver->tempConfigPath();
            } else if (!m_config.customConfigFile.isEmpty()) {
                args << "-F" << m_config.customConfigFile;
            }
            args << "-J" << m_proxyJumpResolver->resolvedJumpArg();
        } else {
            outError = pjErr.isEmpty() ? "Failed to resolve ProxyJump session." : pjErr;
            return nullptr;
        }
    } else {
        if (m_proxyJumpResolver) m_proxyJumpResolver->cleanup();
        if (!m_config.customConfigFile.isEmpty()) {
            args << "-F" << m_config.customConfigFile;
        }
        if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
            args << "-o" << QString("ProxyCommand=%1").arg(m_config.proxyCommand);
        }
    }

    if (m_config.compression) {
        args << "-C";
    }

    for (const QString& opt : m_config.extraOptions) {
        QString trimmed = opt.trimmed();
        if (!trimmed.isEmpty()) {
            args << "-o" << trimmed;
        }
    }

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
    } else {
        args << "-o" << "PreferredAuthentications=keyboard-interactive,password,publickey";
        args << "-o" << "PasswordAuthentication=yes";
        args << "-o" << "PubkeyAuthentication=yes";
    }
    args << "-o" << "NumberOfPasswordPrompts=3";

    QString target = m_config.host;
    if (!m_config.username.isEmpty()) {
        target = m_config.username + "@" + m_config.host;
    }
    args << target;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    AppConfig::appendPortableToolsToPath(env);
    QString askpassPath = AppConfig::instance().resolveAskpassBinary();
    if (!askpassPath.isEmpty() && QFileInfo::exists(askpassPath)) {
        env.insert("SSH_ASKPASS", QDir::toNativeSeparators(askpassPath));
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
    if (!effectiveKeyPassphrase.isEmpty()) {
        env.insert("NICETERM_KEY_PASSPHRASE", effectiveKeyPassphrase);
    }
    CryptoHelper::secureZero(effectiveKeyPassphrase);
    if (!m_config.totpSecret.isEmpty()) {
        env.insert("NICETERM_TOTP_SECRET", m_config.totpSecret);
        env.insert("NICETERM_AUTO_2FA", "1");
    }
    env.insert("NICETERM_THEME", AppConfig::instance().theme);
    if (!AppConfig::instance().sessionConfigPath.isEmpty()) {
        env.insert("NICETERM_SESSION_CONFIG", AppConfig::instance().sessionConfigPath);
    }
    QString filePass = ConfigManager::instance().filePassphrase();
    if (!filePass.isEmpty()) {
        env.insert("NICETERM_FILE_PASSPHRASE", filePass);
    }

    qInfo().noquote() << QString("[SftpClient] Launching '%1' (%2) | ProxyJump=%3 | Command: %4 %5")
                             .arg(m_config.name,
                                  target,
                                  m_proxyJumpResolver && !m_proxyJumpResolver->resolvedJumpArg().isEmpty()
                                      ? m_proxyJumpResolver->resolvedJumpArg()
                                      : QString("(none)"),
                                  sftpExe,
                                  args.join(' '));

    QProcess* proc = processParent ? m_browseProcess : new QProcess(this);
    proc->setProcessEnvironment(env);

    int ptyMaster = -1;
    int ptySlave = -1;
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
    if (outPtyMasterFd) {
        *outPtyMasterFd = -1;
        struct winsize ws {};
        ws.ws_col = 120;
        ws.ws_row = 24;
        if (::openpty(&ptyMaster, &ptySlave, nullptr, nullptr, &ws) == 0) {
            struct termios tio {};
            if (::tcgetattr(ptySlave, &tio) == 0) {
                tio.c_oflag &= ~static_cast<tcflag_t>(ONLCR);
                ::tcsetattr(ptySlave, TCSANOW, &tio);
            }
            ::fcntl(ptyMaster, F_SETFL, ::fcntl(ptyMaster, F_GETFL, 0) | O_NONBLOCK);
            ::fcntl(ptyMaster, F_SETFD, FD_CLOEXEC);
            ::fcntl(ptySlave, F_SETFD, FD_CLOEXEC);
            proc->setChildProcessModifier([ptyMaster, ptySlave]() {
                ::setsid();
                ::ioctl(ptySlave, TIOCSCTTY, 0);
                ::dup2(ptySlave, STDOUT_FILENO);
                if (ptyMaster >= 0) ::close(ptyMaster);
                if (ptySlave > 2) ::close(ptySlave);
            });
            *outPtyMasterFd = ptyMaster;
        }
    }
#else
    Q_UNUSED(outPtyMasterFd);
#endif

    proc->start(sftpExe, args);

#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
    if (ptySlave >= 0) {
        ::close(ptySlave);
        ptySlave = -1;
    }
#endif

    if (!proc->waitForStarted(5000)) {
        outError = QString("Failed to start SFTP process (%1): %2").arg(sftpExe, proc->errorString());
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
        if (ptyMaster >= 0) {
            ::close(ptyMaster);
            if (outPtyMasterFd) *outPtyMasterFd = -1;
        }
#endif
        if (!processParent) {
            proc->deleteLater();
        }
        return nullptr;
    }

    QByteArray batchData = (commands.join("\n") + "\n").toUtf8();
    proc->write(batchData);
    proc->closeWriteChannel();
    return proc;
}

void SftpClient::executeBatchCommands(const QStringList& commands, const QString& opDescription,
                                      std::function<void(bool, const QString&, const QString&)> onComplete) {
    if (m_isBrowsing) {
        emit operationFinished(opDescription, false, "SFTP browser is currently busy with another directory operation.");
        return;
    }

    m_isBrowsing = true;
    m_currentOpDescription = opDescription;
    m_onBrowseComplete = onComplete;
    m_browseStdoutBuffer.clear();
    m_browseStderrBuffer.clear();

    emit operationStarted(opDescription);

    QString err;
    if (!launchSftpBatch(commands, err, this)) {
        m_isBrowsing = false;
        m_onBrowseComplete = nullptr;
        emit operationFinished(opDescription, false, err);
    }
}

void SftpClient::onBrowseProcessReadyRead() {
    if (m_browseProcess) {
        m_browseStdoutBuffer.append(m_browseProcess->readAllStandardOutput());
        m_browseStderrBuffer.append(m_browseProcess->readAllStandardError());
    }
}

void SftpClient::onBrowseProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_isBrowsing = false;
    bool success = (exitStatus == QProcess::NormalExit && exitCode == 0);

    QString stdoutStr = QString::fromUtf8(m_browseStdoutBuffer);
    QString stderrStr = QString::fromUtf8(m_browseStderrBuffer);

    if (m_onBrowseComplete) {
        auto cb = m_onBrowseComplete;
        m_onBrowseComplete = nullptr;
        cb(success, stdoutStr, stderrStr);
    }
}

void SftpClient::listDirectory(const QString& path) {
    QString targetPath = path.isEmpty() ? m_currentDirectory : path;
    if (targetPath.isEmpty()) {
        targetPath = ".";
    }

    QStringList commands;
    if (targetPath != ".") {
        commands << QString("cd %1").arg(escapeSftpPath(targetPath));
    }
    commands << "pwd";
    commands << "ls -la";

    executeBatchCommands(commands, QString("List directory: %1").arg(targetPath),
        [this, targetPath](bool success, const QString& stdoutStr, const QString& stderrStr) {
            if (!success) {
                QString err = stderrStr.trimmed().isEmpty() ? "Directory listing failed" : stderrStr.trimmed();
                emit operationFinished("List Directory", false, err);
                return;
            }

            static QRegularExpression pwdRe(R"(Remote working directory:\s*(.+))");
            auto match = pwdRe.match(stdoutStr);
            if (match.hasMatch()) {
                m_currentDirectory = match.captured(1).trimmed();
            } else if (targetPath != ".") {
                m_currentDirectory = targetPath;
            }

            QList<SftpFileInfo> files = parseLsOutput(stdoutStr);
            emit directoryListed(m_currentDirectory, files);
            emit operationFinished("List Directory", true, QString());
        });
}

QString SftpClient::uploadFile(const QString& localFilePath, const QString& remoteDirectory) {
    QFileInfo localInfo(localFilePath);
    if (!localInfo.exists()) {
        emit operationFinished("Upload", false, QString("Local path does not exist: %1").arg(localFilePath));
        return QString();
    }

    QString id = QUuid::createUuid().toString();
    QString targetDir = remoteDirectory.isEmpty() ? m_currentDirectory : remoteDirectory;
    QString fileName = localInfo.fileName();
    QString remotePath = cleanRemotePath(targetDir, fileName);

    TransferTask task;
    task.id = id;
    task.isUpload = true;
    task.isDirectory = localInfo.isDir();
    task.localPath = localInfo.absoluteFilePath();
    task.remotePath = remotePath;
    task.totalBytes = localInfo.size();
    task.status = "Queued";

    queueTransfer(task);
    return id;
}

QString SftpClient::downloadFile(const QString& remoteFilePath, const QString& localDirectory, qint64 remoteFileSize, bool isDirectory) {
    QString id = QUuid::createUuid().toString();
    QString targetLocalDir = localDirectory.isEmpty() ? QDir::homePath() : localDirectory;
    QFileInfo remoteInfo(remoteFilePath);
    QString fileName = remoteInfo.fileName();
    if (fileName.isEmpty()) {
        QString trimmed = remoteFilePath;
        while (trimmed.endsWith('/') && trimmed.length() > 1) trimmed.chop(1);
        fileName = QFileInfo(trimmed).fileName();
    }
    QString targetLocalFilePath = QDir(targetLocalDir).filePath(fileName);

    TransferTask task;
    task.id = id;
    task.isUpload = false;
    task.isDirectory = isDirectory;
    task.localPath = targetLocalFilePath;
    task.remotePath = remoteFilePath;
    task.totalBytes = remoteFileSize;
    task.status = "Queued";

    // Detect if partial local file exists for resume
    if (!isDirectory) {
        QFileInfo existing(targetLocalFilePath);
        if (existing.exists() && existing.isFile() && existing.size() > 0 && remoteFileSize > 0 && existing.size() < remoteFileSize) {
            task.initialBytes = existing.size();
            task.isResume = true;
        }
    }

    queueTransfer(task);
    return id;
}

void SftpClient::queueTransfer(const TransferTask& task) {
    m_transferQueue.append(task);
    m_totalTasksInBatch = m_completedTasksInBatch + m_transferQueue.size() + m_activeWorkers.size();
    if (!m_isPaused) {
        dispatchTransferWorkers();
    }
}

void SftpClient::pauseTransfer(const QString& id) {
    for (int i = 0; i < m_activeWorkers.size(); ++i) {
        ActiveTransferWorker* w = m_activeWorkers[i];
        if (w->task.id == id) {
            m_activeWorkers.removeAt(i);
            w->isPausing = true;

            qint64 currentBytes = w->lastBytesTransferred;
            if (!w->task.isUpload) {
                QFileInfo fi(w->task.localPath);
                if (fi.exists()) currentBytes = fi.size();
            }
            w->task.initialBytes = currentBytes;
            w->task.isResume = true;
            w->task.status = "Paused";

            QString taskPath = w->task.localPath;
            m_transferQueue.prepend(w->task);

            if (w->process) {
                w->process->disconnect(this);
                if (w->process->state() != QProcess::NotRunning) {
                    w->process->kill();
                    w->process->waitForFinished(500);
                }
                w->process->deleteLater();
            }
            delete w;
            emit transferPaused(id, taskPath);
            updateProgressTimerState();
            if (!m_isPaused) {
                dispatchTransferWorkers();
            }
            return;
        }
    }

    for (auto& task : m_transferQueue) {
        if (task.id == id && task.status == "Queued") {
            task.status = "Paused";
            emit transferPaused(id, task.localPath);
            return;
        }
    }
}

void SftpClient::resumeTransfer(const QString& id) {
    for (auto& task : m_transferQueue) {
        if (task.id == id && task.status == "Paused") {
            task.status = "Queued";
            emit transferResumed(id, task.localPath);
            if (!m_isPaused) {
                dispatchTransferWorkers();
            }
            return;
        }
    }
}

void SftpClient::retryTransfer(const QString& id) {
    for (int i = 0; i < m_failedTasks.size(); ++i) {
        if (m_failedTasks[i].id == id) {
            TransferTask task = m_failedTasks.takeAt(i);
            task.status = "Queued";
            task.error.clear();
            m_transferQueue.append(task);
            m_totalTasksInBatch = m_completedTasksInBatch + m_transferQueue.size() + m_activeWorkers.size();
            if (!m_isPaused) {
                dispatchTransferWorkers();
            }
            return;
        }
    }
}

void SftpClient::dispatchTransferWorkers() {
    if (m_isPaused) {
        return;
    }

    while (m_activeWorkers.size() < m_maxConcurrentTransfers && !m_transferQueue.isEmpty()) {
        int nextIdx = -1;
        for (int i = 0; i < m_transferQueue.size(); ++i) {
            if (m_transferQueue[i].status != "Paused") {
                nextIdx = i;
                break;
            }
        }
        if (nextIdx < 0) {
            break;
        }

        auto* worker = new ActiveTransferWorker();
        worker->task = m_transferQueue.takeAt(nextIdx);
        worker->task.status = "Transferring";
        worker->lastBytesTransferred = worker->task.initialBytes;
        worker->timer.restart();

        QString fileName = QFileInfo(worker->task.localPath).fileName();

        QStringList commands;
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
        commands << "progress";
#endif
        if (worker->task.isUpload) {
            QString targetDir = cleanRemotePath(m_currentDirectory, "");
            if (!targetDir.isEmpty() && targetDir != ".") {
                commands << QString("cd %1").arg(escapeSftpPath(targetDir));
            }
            if (worker->task.isResume) {
                commands << QString("reput %1").arg(escapeSftpPath(worker->task.localPath));
            } else {
                commands << QString("put %1").arg(escapeSftpPath(worker->task.localPath));
            }
        } else {
            QString localDir = QFileInfo(worker->task.localPath).path();
            commands << QString("lcd %1").arg(escapeSftpPath(localDir));
            if (worker->task.isDirectory) {
                commands << QString("get -r %1").arg(escapeSftpPath(worker->task.remotePath));
            } else if (worker->task.isResume) {
                commands << QString("reget %1").arg(escapeSftpPath(worker->task.remotePath));
            } else {
                commands << QString("get %1").arg(escapeSftpPath(worker->task.remotePath));
            }
        }

        QString err;
        int ptyMasterFd = -1;
        QProcess* proc = launchSftpBatch(commands, err, nullptr, &ptyMasterFd);
        if (!proc) {
            worker->task.status = "Failed";
            worker->task.error = err;
            m_failedTasks.append(worker->task);
            emit transferFinished(worker->task.id, worker->task.localPath, worker->task.isUpload, false, err);
            emit operationFinished(worker->task.isUpload ? "Upload" : "Download", false, err);
            delete worker;
            m_completedTasksInBatch++;
            continue;
        }

        worker->process = proc;
        worker->ptyMasterFd = ptyMasterFd;
        m_activeWorkers.append(worker);

#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
        if (ptyMasterFd >= 0) {
            worker->ptyNotifier = new QSocketNotifier(ptyMasterFd, QSocketNotifier::Read, this);
            connect(worker->ptyNotifier, &QSocketNotifier::activated, this, [worker]() {
                char buf[4096];
                while (worker->ptyMasterFd >= 0) {
                    ssize_t n = ::read(worker->ptyMasterFd, buf, sizeof(buf));
                    if (n > 0) {
                        worker->ptyLineBuffer.append(buf, static_cast<qsizetype>(n));
                    } else {
                        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                            if (worker->ptyNotifier) worker->ptyNotifier->setEnabled(false);
                        }
                        break;
                    }
                }
                int start = 0;
                const QByteArray& raw = worker->ptyLineBuffer;
                for (int i = 0; i < raw.size(); ++i) {
                    if (raw.at(i) == '\r' || raw.at(i) == '\n') {
                        QString seg = QString::fromUtf8(raw.mid(start, i - start));
                        start = i + 1;
                        int pct = 0, eta = 0;
                        qint64 bytes = 0;
                        double spd = 0.0;
                        if (SftpClient::parseSftpProgressLine(seg, pct, bytes, spd, eta)) {
                            worker->hasPtyProgress = true;
                            worker->ptyPercent = pct;
                            worker->ptyBytes = bytes;
                            worker->ptySpeedBytesPerSec = spd;
                            worker->ptyEtaSeconds = eta;
                            worker->ptyLastUpdateMs = worker->timer.elapsed();
                        }
                    }
                }
                if (start > 0) {
                    worker->ptyLineBuffer.remove(0, start);
                }
            });
        }
#endif

        connect(proc, &QProcess::readyReadStandardOutput, this, [worker]() {
            if (worker->process) worker->stdoutBuffer.append(worker->process->readAllStandardOutput());
        });
        connect(proc, &QProcess::readyReadStandardError, this, [worker]() {
            if (worker->process) worker->stderrBuffer.append(worker->process->readAllStandardError());
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this, worker](int exitCode, QProcess::ExitStatus exitStatus) {
            onWorkerFinished(worker, exitCode, exitStatus);
        });

        emit transferStarted(worker->task.id, fileName, worker->task.isUpload);
    }

    updateProgressTimerState();

    if (m_activeWorkers.isEmpty() && m_transferQueue.isEmpty() && !m_isPaused) {
        m_totalTasksInBatch = 0;
        m_completedTasksInBatch = 0;
        if (!m_isBrowsing) {
            listDirectory(m_currentDirectory);
        }
    }
}

void SftpClient::onWorkerFinished(ActiveTransferWorker* worker, int exitCode, QProcess::ExitStatus exitStatus) {
    if (!m_activeWorkers.removeOne(worker)) {
        return;
    }

    bool success = (exitStatus == QProcess::NormalExit && exitCode == 0);
    QString stderrStr = QString::fromUtf8(worker->stderrBuffer);
    TransferTask task = worker->task;
    bool wasPausing = worker->isPausing;

    if (worker->process) {
        worker->process->deleteLater();
    }
    delete worker;

    if (wasPausing) {
        updateProgressTimerState();
        return;
    }

    if (success) {
        task.status = "Completed";
        emit transferFinished(task.id, task.localPath, task.isUpload, true, QString());
        emit operationFinished(task.isUpload ? "Upload" : "Download", true, QString());
    } else {
        QString err = stderrStr.trimmed().isEmpty()
            ? (task.isUpload ? "Upload failed" : "Download failed")
            : stderrStr.trimmed();
        task.status = "Failed";
        task.error = err;
        m_failedTasks.append(task);
        emit transferFinished(task.id, task.localPath, task.isUpload, false, err);
        emit operationFinished(task.isUpload ? "Upload" : "Download", false, err);
    }

    m_completedTasksInBatch++;
    if (!m_isPaused) {
        dispatchTransferWorkers();
    } else {
        updateProgressTimerState();
    }
}

void SftpClient::pauseTransfers() {
    if (m_isPaused) return;
    m_isPaused = true;

    auto workers = m_activeWorkers;
    m_activeWorkers.clear();
    for (int i = workers.size() - 1; i >= 0; --i) {
        ActiveTransferWorker* w = workers[i];
        w->isPausing = true;

        qint64 currentBytes = w->lastBytesTransferred;
        if (!w->task.isUpload) {
            QFileInfo fi(w->task.localPath);
            if (fi.exists()) currentBytes = fi.size();
        }
        w->task.initialBytes = currentBytes;
        w->task.isResume = true;
        w->task.status = "Paused";

        QString taskId = w->task.id;
        QString taskPath = w->task.localPath;
        m_transferQueue.prepend(w->task);

        if (w->process) {
            w->process->disconnect(this);
            if (w->process->state() != QProcess::NotRunning) {
                w->process->kill();
                w->process->waitForFinished(500);
            }
            w->process->deleteLater();
        }
        delete w;
        emit transferPaused(taskId, taskPath);
    }

    for (auto& task : m_transferQueue) {
        if (task.status == "Queued") {
            task.status = "Paused";
            emit transferPaused(task.id, task.localPath);
        }
    }
    updateProgressTimerState();
}

void SftpClient::resumeTransfers() {
    if (!m_isPaused) return;
    m_isPaused = false;

    for (auto& task : m_transferQueue) {
        if (task.status == "Paused") {
            task.status = "Queued";
            emit transferResumed(task.id, task.localPath);
        }
    }

    dispatchTransferWorkers();
}

void SftpClient::retryFailedTransfers() {
    if (m_failedTasks.isEmpty()) return;

    for (auto task : m_failedTasks) {
        task.status = "Queued";
        task.error.clear();
        m_transferQueue.append(task);
    }
    m_failedTasks.clear();

    m_totalTasksInBatch = m_completedTasksInBatch + m_transferQueue.size() + m_activeWorkers.size();
    if (!m_isPaused) {
        dispatchTransferWorkers();
    }
}

void SftpClient::cancelTransfer(const QString& id) {
    for (int i = 0; i < m_activeWorkers.size(); ++i) {
        ActiveTransferWorker* w = m_activeWorkers[i];
        if (w->task.id == id) {
            m_activeWorkers.removeAt(i);
            QString path = w->task.localPath;
            bool isUp = w->task.isUpload;
            if (w->process) {
                w->process->disconnect(this);
                if (w->process->state() != QProcess::NotRunning) {
                    w->process->kill();
                    w->process->waitForFinished(500);
                }
                w->process->deleteLater();
            }
            delete w;

            emit transferFinished(id, path, isUp, false, "Cancelled");
            updateProgressTimerState();
            if (!m_isPaused) {
                dispatchTransferWorkers();
            }
            return;
        }
    }

    for (int i = 0; i < m_transferQueue.size(); ++i) {
        if (m_transferQueue[i].id == id) {
            auto task = m_transferQueue.takeAt(i);
            emit transferFinished(id, task.localPath, task.isUpload, false, "Cancelled");
            return;
        }
    }
}

void SftpClient::updateProgressTimerState() {
    if (!m_progressTimer) return;
    if (!m_activeWorkers.isEmpty()) {
        if (!m_progressTimer->isActive()) m_progressTimer->start();
    } else {
        if (m_progressTimer->isActive()) m_progressTimer->stop();
    }
}

qint64 SftpClient::getUploadBytesTransferred(ActiveTransferWorker* worker) const {
#ifdef Q_OS_LINUX
    if (!worker || !worker->process || worker->process->state() == QProcess::NotRunning) return -1;
    qint64 pid = worker->process->processId();
    if (pid <= 0) return -1;

    QString canonicalTarget = QFileInfo(worker->task.localPath).canonicalFilePath();
    if (canonicalTarget.isEmpty()) canonicalTarget = worker->task.localPath;

    QDir fdDir(QString("/proc/%1/fd").arg(pid));
    const QStringList entries = fdDir.entryList(QDir::Files);
    for (const QString& entry : entries) {
        QString linkTarget = QFile::symLinkTarget(fdDir.absoluteFilePath(entry));
        if (linkTarget == canonicalTarget) {
            QFile fdInfo(QString("/proc/%1/fdinfo/%2").arg(pid).arg(entry));
            if (fdInfo.open(QIODevice::ReadOnly)) {
                while (!fdInfo.atEnd()) {
                    QByteArray line = fdInfo.readLine();
                    if (line.startsWith("pos:")) {
                        bool ok = false;
                        qint64 pos = line.mid(4).trimmed().toLongLong(&ok);
                        if (ok && pos >= 0) return pos;
                    }
                }
            }
        }
    }
#else
    Q_UNUSED(worker);
#endif
    return -1;
}

void SftpClient::onProgressTick() {
    if (m_activeWorkers.isEmpty()) return;

    for (ActiveTransferWorker* worker : m_activeWorkers) {
        qint64 currentBytes = 0;
        qint64 totalBytes = worker->task.totalBytes;
        int percent = 0;
        double speedBps = worker->smoothedSpeed;
        int etaSeconds = 0;

        if (!worker->task.isUpload && !worker->task.isDirectory) {
            // #2: Downloads write directly to localPath; disk size updates smoothly every tick
            QFileInfo fi(worker->task.localPath);
            if (fi.exists()) {
                currentBytes = fi.size();
            } else if (worker->hasPtyProgress) {
                currentBytes = worker->ptyBytes;
            }
            if (totalBytes > 0 && currentBytes > totalBytes) {
                currentBytes = totalBytes;
            }

            qint64 nowMs = worker->timer.elapsed();
            qint64 dt = nowMs - worker->lastTimeMs;
            if (dt >= 150) {
                qint64 deltaBytes = currentBytes - worker->lastBytesTransferred;
                if (deltaBytes >= 0 && dt > 0) {
                    double instantSpeed = (deltaBytes * 1000.0) / dt;
                    if (worker->smoothedSpeed <= 0.0) {
                        worker->smoothedSpeed = instantSpeed;
                    } else {
                        worker->smoothedSpeed = 0.7 * worker->smoothedSpeed + 0.3 * instantSpeed;
                    }
                }
                worker->lastBytesTransferred = currentBytes;
                worker->lastTimeMs = nowMs;
            }

            if (totalBytes > 0) {
                percent = qBound(0, int((currentBytes * 100) / totalBytes), 100);
            } else if (worker->hasPtyProgress) {
                percent = worker->ptyPercent;
            }
            speedBps = (worker->hasPtyProgress && worker->ptySpeedBytesPerSec > 0.0)
                ? worker->ptySpeedBytesPerSec
                : worker->smoothedSpeed;
            if (speedBps > 512.0 && totalBytes > currentBytes) {
                etaSeconds = int((totalBytes - currentBytes) / speedBps);
            } else if (worker->hasPtyProgress) {
                etaSeconds = worker->ptyEtaSeconds;
            }
        } else if (worker->hasPtyProgress) {
            // #1: Interpolate between sftp's 1s PTY ticks using reported speed
            speedBps = worker->ptySpeedBytesPerSec;
            if (worker->ptyPercent >= 100 && totalBytes > 0) {
                currentBytes = totalBytes;
                percent = 100;
                etaSeconds = 0;
            } else {
                qint64 elapsedSincePty = std::clamp<qint64>(worker->timer.elapsed() - worker->ptyLastUpdateMs, 0, 1100);
                qint64 interpBytes = worker->ptyBytes +
                    static_cast<qint64>((static_cast<double>(elapsedSincePty) * speedBps) / 1000.0);
                currentBytes = qMax(worker->ptyBytes, interpBytes);
                if (totalBytes > 0) {
                    if (currentBytes >= totalBytes) {
                        currentBytes = totalBytes - 1;
                    }
                    percent = qBound(0, int((currentBytes * 100) / totalBytes), 99);
                } else {
                    percent = worker->ptyPercent;
                }
                if (speedBps > 512.0 && totalBytes > currentBytes) {
                    etaSeconds = int((totalBytes - currentBytes) / speedBps);
                } else {
                    etaSeconds = worker->ptyEtaSeconds;
                }
            }
            worker->lastBytesTransferred = currentBytes;
            worker->smoothedSpeed = speedBps;
        } else {
            if (worker->task.isUpload) {
                qint64 pos = getUploadBytesTransferred(worker);
                currentBytes = (pos >= 0) ? pos : worker->lastBytesTransferred;
            } else {
                QFileInfo fi(worker->task.localPath);
                if (fi.exists()) {
                    currentBytes = fi.size();
                }
            }

            qint64 nowMs = worker->timer.elapsed();
            qint64 dt = nowMs - worker->lastTimeMs;
            if (dt >= 150) {
                qint64 deltaBytes = currentBytes - worker->lastBytesTransferred;
                if (deltaBytes >= 0 && dt > 0) {
                    double instantSpeed = (deltaBytes * 1000.0) / dt;
                    if (worker->smoothedSpeed <= 0.0) {
                        worker->smoothedSpeed = instantSpeed;
                    } else {
                        worker->smoothedSpeed = 0.7 * worker->smoothedSpeed + 0.3 * instantSpeed;
                    }
                }
                worker->lastBytesTransferred = currentBytes;
                worker->lastTimeMs = nowMs;
            }

            if (totalBytes > 0) {
                percent = qBound(0, int((currentBytes * 100) / totalBytes), 100);
            }
            speedBps = worker->smoothedSpeed;
            if (worker->smoothedSpeed > 512.0 && totalBytes > currentBytes) {
                etaSeconds = int((totalBytes - currentBytes) / worker->smoothedSpeed);
            }
        }

        TransferProgress p;
        p.id = worker->task.id;
        p.fileName = QFileInfo(worker->task.localPath).fileName();
        p.isUpload = worker->task.isUpload;
        p.bytesTransferred = currentBytes;
        p.totalBytes = totalBytes;
        p.speedBytesPerSec = speedBps;
        p.percent = percent;
        p.etaSeconds = etaSeconds;
        p.queueIndex = m_completedTasksInBatch + 1;
        p.queueTotal = qMax(1, m_totalTasksInBatch);

        emit transferProgress(p);
    }
}

void SftpClient::createDirectory(const QString& path) {
    QStringList commands;
    commands << QString("mkdir %1").arg(escapeSftpPath(path));

    executeBatchCommands(commands, QString("Create Directory: %1").arg(path),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Create Directory", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                emit operationFinished("Create Directory", false, stderrStr.trimmed());
            }
        });
}

void SftpClient::createSymlink(const QString& target, const QString& linkPath) {
    QStringList commands;
    commands << QString("symlink %1 %2").arg(escapeSftpPath(target), escapeSftpPath(linkPath));

    executeBatchCommands(commands, QString("Create Symlink: %1 -> %2").arg(linkPath, target),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Create Symlink", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                QString err = stderrStr.trimmed().isEmpty() ? "Failed to create symlink" : stderrStr.trimmed();
                emit operationFinished("Create Symlink", false, err);
            }
        });
}

void SftpClient::removeFile(const QString& path) {
    QStringList commands;
    commands << QString("rm %1").arg(escapeSftpPath(path));

    executeBatchCommands(commands, QString("Delete File: %1").arg(path),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Delete File", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                emit operationFinished("Delete File", false, stderrStr.trimmed());
            }
        });
}

void SftpClient::removeDirectory(const QString& path) {
    QStringList commands;
    commands << QString("rmdir %1").arg(escapeSftpPath(path));

    executeBatchCommands(commands, QString("Delete Directory: %1").arg(path),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Delete Directory", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                emit operationFinished("Delete Directory", false, stderrStr.trimmed());
            }
        });
}

void SftpClient::rename(const QString& oldPath, const QString& newPath) {
    QStringList commands;
    commands << QString("rename %1 %2").arg(escapeSftpPath(oldPath), escapeSftpPath(newPath));

    executeBatchCommands(commands, QString("Rename: %1 -> %2").arg(oldPath, newPath),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Rename", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                emit operationFinished("Rename", false, stderrStr.trimmed());
            }
        });
}

void SftpClient::changePermissions(const QString& path, const QString& mode) {
    QStringList commands;
    commands << QString("chmod %1 %2").arg(mode, escapeSftpPath(path));

    executeBatchCommands(commands, QString("Chmod %1 %2").arg(mode, path),
        [this](bool success, const QString& stdoutStr, const QString& stderrStr) {
            Q_UNUSED(stdoutStr);
            if (success) {
                emit operationFinished("Chmod", true, QString());
                listDirectory(m_currentDirectory);
            } else {
                emit operationFinished("Chmod", false, stderrStr.trimmed());
            }
        });
}

} // namespace NiceTerm
