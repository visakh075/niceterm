#include "LocalBackend.h"
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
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
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        args = m_config.localShellArgs.split(' ', Qt::SkipEmptyParts);
#else
        args = m_config.localShellArgs.split(' ', QString::SkipEmptyParts);
#endif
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
        emit errorOccurred(QString("Failed to launch local shell '%1'").arg(shell));
        emit disconnected(QString("Shell launch failed: %1").arg(shell));
        return;
    }

    m_connected = true;
    emit connected();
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

void LocalBackend::onPtyReadyRead(const QByteArray& data) {
    if (!data.isEmpty()) {
        emit dataReceived(data);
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

