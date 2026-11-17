#include "SftpClient.h"
#include "../core/AppConfig.h"
#include "../core/ConfigManager.h"
#include <QRegularExpression>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QDebug>
#include <algorithm>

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

SftpClient::SftpClient(QObject* parent) : QObject(parent) {
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &SftpClient::onProcessReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &SftpClient::onProcessReadyRead);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SftpClient::onProcessFinished);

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

void SftpClient::cancelCurrentOperation() {
    stopProgressTracking();
    m_transferQueue.clear();
    m_failedTasks.clear();
    m_isTransferring = false;
    m_isPaused = false;
    m_isPausing = false;
    m_totalTasksInBatch = 0;
    m_completedTasksInBatch = 0;

    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    m_isBusy = false;
    m_onComplete = nullptr;
}

void SftpClient::executeBatchCommands(const QStringList& commands, const QString& opDescription,
                                      std::function<void(bool, const QString&, const QString&)> onComplete) {
    if (m_isBusy) {
        emit operationFinished(opDescription, false, "SFTP client is currently busy with another operation.");
        return;
    }

    m_isBusy = true;
    m_currentOpDescription = opDescription;
    m_onComplete = onComplete;
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();

    emit operationStarted(opDescription);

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

    if (m_config.port > 0 && m_config.port != 22) {
        args << "-P" << QString::number(m_config.port);
    }
    if (!m_config.keyPath.isEmpty()) {
        args << "-i" << m_config.keyPath;
    }
    if (!m_config.customConfigFile.isEmpty()) {
        args << "-F" << m_config.customConfigFile;
    }
    if (m_config.proxyType == "ProxyJump" && !m_config.proxyJump.isEmpty()) {
        args << "-J" << m_config.proxyJump;
    } else if (m_config.proxyType == "ProxyCommand" && !m_config.proxyCommand.isEmpty()) {
        args << "-o" << QString("ProxyCommand=%1").arg(m_config.proxyCommand);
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
    QString askpassPath = AppConfig::instance().resolveAskpassBinary();
    env.insert("SSH_ASKPASS", askpassPath);
    env.insert("SSH_ASKPASS_REQUIRE", "force");

    env.insert("NICETERM_SSH_HOST", m_config.host);
    env.insert("NICETERM_SSH_USER", m_config.username);
    env.insert("NICETERM_SSH_PORT", QString::number(m_config.port > 0 ? m_config.port : 22));
    if (!m_config.id.isEmpty()) {
        env.insert("NICETERM_SESSION_ID", m_config.id);
    }
    if (!m_config.password.isEmpty()) {
        env.insert("NICETERM_SSH_PASSWORD", m_config.password);
    }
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

    m_process->setProcessEnvironment(env);
    m_process->start(sftpExe, args);

    if (!m_process->waitForStarted(5000)) {
        m_isBusy = false;
        QString err = QString("Failed to start SFTP process (%1): %2").arg(sftpExe, m_process->errorString());
        emit operationFinished(opDescription, false, err);
        return;
    }

    QByteArray batchData = (commands.join("\n") + "\n").toUtf8();
    m_process->write(batchData);
    m_process->closeWriteChannel();
}

void SftpClient::onProcessReadyRead() {
    if (m_process) {
        m_stdoutBuffer.append(m_process->readAllStandardOutput());
        m_stderrBuffer.append(m_process->readAllStandardError());
    }
}

void SftpClient::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_isBusy = false;
    bool success = (exitStatus == QProcess::NormalExit && exitCode == 0);

    QString stdoutStr = QString::fromUtf8(m_stdoutBuffer);
    QString stderrStr = QString::fromUtf8(m_stderrBuffer);

    if (m_onComplete) {
        auto cb = m_onComplete;
        m_onComplete = nullptr;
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
    if (!m_isTransferring && !m_isPaused) {
        m_totalTasksInBatch = m_transferQueue.size();
        m_completedTasksInBatch = 0;
        processNextTransferTask();
    } else {
        m_totalTasksInBatch = m_completedTasksInBatch + m_transferQueue.size() + (m_isTransferring ? 1 : 0);
    }
}

void SftpClient::processNextTransferTask() {
    if (m_isPaused) {
        return;
    }

    if (m_transferQueue.isEmpty()) {
        m_isTransferring = false;
        m_totalTasksInBatch = 0;
        m_completedTasksInBatch = 0;
        listDirectory(m_currentDirectory);
        return;
    }

    m_isTransferring = true;
    m_activeTask = m_transferQueue.takeFirst();
    m_activeTask.status = "Transferring";

    QString fileName = QFileInfo(m_activeTask.localPath).fileName();
    QString opName = m_activeTask.isUpload ? QString("Upload: %1").arg(fileName) : QString("Download: %1").arg(fileName);

    emit transferStarted(m_activeTask.id, fileName, m_activeTask.isUpload);

    QStringList commands;
    if (m_activeTask.isUpload) {
        QString targetDir = cleanRemotePath(m_currentDirectory, "");
        if (!targetDir.isEmpty() && targetDir != ".") {
            commands << QString("cd %1").arg(escapeSftpPath(targetDir));
        }
        if (m_activeTask.isResume) {
            commands << QString("reput %1").arg(escapeSftpPath(m_activeTask.localPath));
        } else {
            commands << QString("put %1").arg(escapeSftpPath(m_activeTask.localPath));
        }
    } else {
        QString localDir = QFileInfo(m_activeTask.localPath).path();
        commands << QString("lcd %1").arg(escapeSftpPath(localDir));
        if (m_activeTask.isDirectory) {
            commands << QString("get -r %1").arg(escapeSftpPath(m_activeTask.remotePath));
        } else if (m_activeTask.isResume) {
            commands << QString("reget %1").arg(escapeSftpPath(m_activeTask.remotePath));
        } else {
            commands << QString("get %1").arg(escapeSftpPath(m_activeTask.remotePath));
        }
    }

    startProgressTracking();

    executeBatchCommands(commands, opName, [this, fileName](bool success, const QString& stdoutStr, const QString& stderrStr) {
        Q_UNUSED(stdoutStr);
        stopProgressTracking();

        if (m_isPausing) {
            return;
        }

        if (success) {
            m_activeTask.status = "Completed";
            emit transferFinished(m_activeTask.id, m_activeTask.localPath, m_activeTask.isUpload, true, QString());
            emit operationFinished(m_activeTask.isUpload ? "Upload" : "Download", true, QString());
        } else {
            QString err = stderrStr.trimmed().isEmpty()
                ? (m_activeTask.isUpload ? "Upload failed" : "Download failed")
                : stderrStr.trimmed();
            m_activeTask.status = "Failed";
            m_activeTask.error = err;
            m_failedTasks.append(m_activeTask);
            emit transferFinished(m_activeTask.id, m_activeTask.localPath, m_activeTask.isUpload, false, err);
            emit operationFinished(m_activeTask.isUpload ? "Upload" : "Download", false, err);
        }

        m_completedTasksInBatch++;
        if (!m_isPaused) {
            processNextTransferTask();
        } else {
            m_isTransferring = false;
        }
    });
}

void SftpClient::pauseTransfers() {
    if (m_isPaused) return;
    m_isPaused = true;

    if (m_isTransferring && m_process && m_process->state() != QProcess::NotRunning) {
        m_isPausing = true;
        stopProgressTracking();

        qint64 currentBytes = m_lastBytesTransferred;
        if (!m_activeTask.isUpload) {
            QFileInfo fi(m_activeTask.localPath);
            if (fi.exists()) currentBytes = fi.size();
        }

        m_activeTask.initialBytes = currentBytes;
        m_activeTask.isResume = true;
        m_activeTask.status = "Paused";

        QString taskId = m_activeTask.id;
        QString taskPath = m_activeTask.localPath;

        m_transferQueue.prepend(m_activeTask);

        m_process->kill();
        m_process->waitForFinished(500);

        m_isTransferring = false;
        m_isBusy = false;
        m_isPausing = false;
        m_onComplete = nullptr;

        emit transferPaused(taskId, taskPath);
    } else {
        for (auto& task : m_transferQueue) {
            if (task.status == "Queued") {
                task.status = "Paused";
                emit transferPaused(task.id, task.localPath);
            }
        }
    }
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

    if (!m_isTransferring && !m_transferQueue.isEmpty()) {
        processNextTransferTask();
    }
}

void SftpClient::retryFailedTransfers() {
    if (m_failedTasks.isEmpty()) return;

    for (auto task : m_failedTasks) {
        task.status = "Queued";
        task.error.clear();
        m_transferQueue.append(task);
    }
    m_failedTasks.clear();

    if (!m_isTransferring && !m_isPaused) {
        m_totalTasksInBatch = m_transferQueue.size();
        m_completedTasksInBatch = 0;
        processNextTransferTask();
    }
}

void SftpClient::cancelTransfer(const QString& id) {
    if (m_isTransferring && m_activeTask.id == id) {
        stopProgressTracking();
        QString path = m_activeTask.localPath;
        bool isUp = m_activeTask.isUpload;

        if (m_process && m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(500);
        }
        m_isTransferring = false;
        m_isBusy = false;
        m_onComplete = nullptr;

        emit transferFinished(id, path, isUp, false, "Cancelled");
        if (!m_isPaused && !m_transferQueue.isEmpty()) {
            processNextTransferTask();
        }
        return;
    }

    for (int i = 0; i < m_transferQueue.size(); ++i) {
        if (m_transferQueue[i].id == id) {
            auto task = m_transferQueue.takeAt(i);
            emit transferFinished(id, task.localPath, task.isUpload, false, "Cancelled");
            return;
        }
    }
}

void SftpClient::startProgressTracking() {
    m_lastBytesTransferred = m_activeTask.initialBytes;
    m_lastTimeMs = 0;
    m_smoothedSpeed = 0.0;
    m_transferTimer.restart();
    if (m_progressTimer) {
        m_progressTimer->start();
    }
}

void SftpClient::stopProgressTracking() {
    if (m_progressTimer && m_progressTimer->isActive()) {
        m_progressTimer->stop();
    }
}

qint64 SftpClient::getUploadBytesTransferred() {
#ifdef Q_OS_LINUX
    if (!m_process || m_process->state() == QProcess::NotRunning) return -1;
    qint64 pid = m_process->processId();
    if (pid <= 0) return -1;

    QString canonicalTarget = QFileInfo(m_activeTask.localPath).canonicalFilePath();
    if (canonicalTarget.isEmpty()) canonicalTarget = m_activeTask.localPath;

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
#endif
    return -1;
}

void SftpClient::onProgressTick() {
    if (!m_isTransferring) return;

    qint64 currentBytes = 0;
    qint64 totalBytes = m_activeTask.totalBytes;

    if (m_activeTask.isUpload) {
        qint64 pos = getUploadBytesTransferred();
        if (pos >= 0) {
            currentBytes = pos;
        } else {
            currentBytes = m_lastBytesTransferred;
        }
    } else {
        QFileInfo fi(m_activeTask.localPath);
        if (fi.exists()) {
            currentBytes = fi.size();
        }
    }

    qint64 nowMs = m_transferTimer.elapsed();
    qint64 dt = nowMs - m_lastTimeMs;
    if (dt >= 150) {
        qint64 deltaBytes = currentBytes - m_lastBytesTransferred;
        if (deltaBytes >= 0 && dt > 0) {
            double instantSpeed = (deltaBytes * 1000.0) / dt;
            if (m_smoothedSpeed <= 0.0) {
                m_smoothedSpeed = instantSpeed;
            } else {
                m_smoothedSpeed = 0.7 * m_smoothedSpeed + 0.3 * instantSpeed;
            }
        }
        m_lastBytesTransferred = currentBytes;
        m_lastTimeMs = nowMs;
    }

    int percent = 0;
    if (totalBytes > 0) {
        percent = qBound(0, int((currentBytes * 100) / totalBytes), 100);
    }

    int etaSeconds = 0;
    if (m_smoothedSpeed > 512.0 && totalBytes > currentBytes) {
        etaSeconds = int((totalBytes - currentBytes) / m_smoothedSpeed);
    }

    TransferProgress p;
    p.id = m_activeTask.id;
    p.fileName = QFileInfo(m_activeTask.localPath).fileName();
    p.isUpload = m_activeTask.isUpload;
    p.bytesTransferred = currentBytes;
    p.totalBytes = totalBytes;
    p.speedBytesPerSec = m_smoothedSpeed;
    p.percent = percent;
    p.etaSeconds = etaSeconds;
    p.queueIndex = m_completedTasksInBatch + 1;
    p.queueTotal = qMax(1, m_totalTasksInBatch);

    emit transferProgress(p);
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
