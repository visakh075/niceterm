#include "LocalBackend.h"
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QProcess>
#include <QTimer>
#include <QDebug>

namespace NiceTerm {

LocalBackend::LocalBackend(QObject* parent) : ITerminalBackend(parent) {}

LocalBackend::~LocalBackend() {
    disconnectSession();
}

void LocalBackend::connectSession(const SessionConfig& config) {
    m_config = config;

    if (m_pty) {
        m_pty->terminate();
        m_pty->deleteLater();
        m_pty = nullptr;
    }

    m_pty = new PtyProcess(this);
    m_initialCommandSent = false;
    connect(m_pty, &PtyProcess::readyRead, this, &LocalBackend::onPtyReadyRead);
    connect(m_pty, &PtyProcess::finished, this, &LocalBackend::onPtyFinished);
    connect(m_pty, &PtyProcess::errorOccurred, this, &LocalBackend::onPtyError);

    QString shell = m_config.localShell.trimmed();
    if (shell.isEmpty()) {
        shell = defaultShell();
    }
    m_actualShell = shell;

    QStringList args;
    if (!m_config.localShellArgs.trimmed().isEmpty()) {
        args = QProcess::splitCommand(m_config.localShellArgs);
    } else {
#ifndef Q_OS_WIN
        if (shell.endsWith("bash") || shell.endsWith("zsh")) {
            args << "-l"; // Login shell so PATH and profile aliases load
        }
#endif
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!env.contains("TERM") || env.value("TERM").isEmpty()) {
        env.insert("TERM", "xterm-256color");
    }
    env.insert("COLORTERM", "truecolor");
    m_pty->setProcessEnvironment(env);

    QString workDir = m_config.workingDirectory.trimmed();
    if (workDir.isEmpty() || !QDir(workDir).exists()) {
        workDir = QDir::homePath();
    }
    m_pty->setWorkingDirectory(workDir);

    if (!m_pty->start(shell, args, m_rows, m_cols)) {
        qWarning().noquote() << QString("[LocalBackend] Failed to launch '%1' in %2").arg(shell, workDir);
        emit errorOccurred(QString("Failed to launch local shell '%1'").arg(shell));
        emit disconnected(QString("Shell launch failed: %1").arg(shell));
        return;
    }

    m_connected = true;
    qInfo().noquote() << QString("[LocalBackend] Started '%1' in %2").arg(shell, workDir);
    emit connected();
    if (!m_config.initialCommand.trimmed().isEmpty()) {
        QTimer::singleShot(400, this, &LocalBackend::sendInitialCommandIfPending);
    }
}

void LocalBackend::disconnectSession() {
    if (m_pty) {
        if (m_pty->isRunning()) {
            m_pty->terminate();
        }
        m_pty->deleteLater();
        m_pty = nullptr;
    }

    if (m_connected) {
        m_connected = false;
        qInfo().noquote() << QString("[LocalBackend] Disconnected '%1'").arg(m_config.name);
        emit disconnected("Local session ended.");
    }
}

void LocalBackend::writeData(const QByteArray& data) {
    if (m_connected && m_pty && m_pty->isRunning()) {
        m_pty->write(data);
    }
}

void LocalBackend::resizePty(int rows, int cols) {
    m_rows = rows > 0 ? rows : 24;
    m_cols = cols > 0 ? cols : 80;
    if (m_pty) {
        m_pty->resize(m_rows, m_cols);
    }
}

bool LocalBackend::isConnected() const {
    return m_connected && m_pty && m_pty->isRunning();
}

QString LocalBackend::statusString() const {
    if (!isConnected()) {
        return "Disconnected";
    }
    return QString("Local: %1").arg(QFileInfo(m_actualShell).fileName());
}

QString LocalBackend::defaultShell() {
#ifdef Q_OS_WIN
    QString pwsh = QStandardPaths::findExecutable("powershell.exe");
    if (!pwsh.isEmpty()) return pwsh;
    QString cmd = QStandardPaths::findExecutable("cmd.exe");
    if (!cmd.isEmpty()) return cmd;
    return "cmd.exe";
#else
    QByteArray envShell = qgetenv("SHELL");
    if (!envShell.isEmpty()) {
        QString s = QString::fromLocal8Bit(envShell);
        if (QFile::exists(s)) return s;
    }
    if (QFile::exists("/bin/bash")) return "/bin/bash";
    if (QFile::exists("/usr/bin/bash")) return "/usr/bin/bash";
    if (QFile::exists("/bin/zsh")) return "/bin/zsh";
    return "/bin/sh";
#endif
}

QStringList LocalBackend::availableShells() {
    QStringList shells;
#ifdef Q_OS_WIN
    for (const QString& name : {"powershell.exe", "pwsh.exe", "cmd.exe", "wsl.exe", "bash.exe"}) {
        QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty() && !shells.contains(path)) {
            shells.append(path);
        }
    }
#else
    for (const QString& s : {"/bin/bash", "/usr/bin/bash", "/bin/zsh", "/usr/bin/zsh", "/bin/fish", "/usr/bin/fish", "/bin/sh"}) {
        if (QFile::exists(s) && !shells.contains(s)) {
            shells.append(s);
        }
    }
#endif
    return shells;
}

void LocalBackend::sendInitialCommandIfPending() {
    if (m_initialCommandSent || !m_connected || !m_pty || !m_pty->isRunning()) {
        return;
    }
    QString cmd = m_config.initialCommand;
    cmd.replace("\r\n", "\n");
    if (cmd.trimmed().isEmpty()) {
        m_initialCommandSent = true;
        return;
    }
    if (!cmd.endsWith('\n')) {
        cmd.append('\n');
    }
    m_initialCommandSent = true;
    m_pty->write(cmd.toUtf8());
}

void LocalBackend::onPtyReadyRead(const QByteArray& data) {
    if (!data.isEmpty()) {
        emit dataReceived(data);
        if (!m_initialCommandSent && !m_config.initialCommand.trimmed().isEmpty()) {
            QTimer::singleShot(50, this, &LocalBackend::sendInitialCommandIfPending);
        }
    }
}

void LocalBackend::onPtyFinished(int exitCode) {
    m_connected = false;
    emit disconnected(QString("Process exited with code %1.").arg(exitCode));
}

void LocalBackend::onPtyError(const QString& error) {
    emit errorOccurred(error);
}

} // namespace NiceTerm

