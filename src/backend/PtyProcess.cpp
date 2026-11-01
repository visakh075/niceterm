#include "PtyProcess.h"
#include <QDebug>

#ifndef Q_OS_WIN
#include <pty.h>
#include <utmp.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <signal.h>
#include <cerrno>
#endif

namespace NiceTerm {

PtyProcess::PtyProcess(QObject* parent) : QObject(parent) {}

PtyProcess::~PtyProcess() {
    terminate();
    cleanup();
}

#ifndef Q_OS_WIN

bool PtyProcess::start(const QString& program, const QStringList& arguments, int rows, int cols) {
    cleanup();
    m_rows = rows > 0 ? rows : 24;
    m_cols = cols > 0 ? cols : 80;

    struct winsize ws;
    ws.ws_row = static_cast<unsigned short>(m_rows);
    ws.ws_col = static_cast<unsigned short>(m_cols);
    ws.ws_xpixel = 0;
    ws.ws_ypixel = 0;

    int slaveFd = -1;
    if (openpty(&m_masterFd, &slaveFd, nullptr, nullptr, &ws) != 0) {
        emit errorOccurred("Failed to allocate pseudo-terminal (openpty failed).");
        return false;
    }

    // Set master FD to non-blocking
    int flags = fcntl(m_masterFd, F_GETFL, 0);
    fcntl(m_masterFd, F_SETFL, flags | O_NONBLOCK);

    pid_t pid = fork();
    if (pid < 0) {
        close(m_masterFd);
        close(slaveFd);
        m_masterFd = -1;
        emit errorOccurred("Failed to fork PTY child process.");
        return false;
    }

    if (pid == 0) {
        // Child Process
        close(m_masterFd);
        login_tty(slaveFd);

        // Change working directory if specified
        if (!m_workingDirectory.isEmpty()) {
            if (chdir(m_workingDirectory.toLocal8Bit().constData()) != 0) {
                // Ignore error and continue
            }
        }

        // Apply environment variables
        QStringList envList = m_environment.toStringList();
        for (const QString& entry : envList) {
            int eq = entry.indexOf('=');
            if (eq > 0) {
                QString k = entry.left(eq);
                QString v = entry.mid(eq + 1);
                setenv(k.toLocal8Bit().constData(), v.toLocal8Bit().constData(), 1);
            }
        }

        // Build argv
        QVector<QByteArray> argBytes;
        argBytes.append(program.toLocal8Bit());
        for (const QString& arg : arguments) {
            argBytes.append(arg.toLocal8Bit());
        }

        QVector<char*> argv;
        for (QByteArray& ba : argBytes) {
            argv.append(ba.data());
        }
        argv.append(nullptr);

        execvp(argv[0], argv.data());
        _exit(127);
    }

    // Parent Process
    close(slaveFd);
    m_pid = pid;

    m_readNotifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Read, this);
    connect(m_readNotifier, &QSocketNotifier::activated, this, &PtyProcess::onSocketReadReady);

    return true;
}

void PtyProcess::onSocketReadReady() {
    if (m_masterFd < 0) return;

    char buffer[4096];
    while (true) {
        ssize_t n = read(m_masterFd, buffer, sizeof(buffer));
        if (n > 0) {
            emit readyRead(QByteArray(buffer, static_cast<int>(n)));
        } else if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break; // All currently available data has been read
            }
            // Read error or EIO (slave process closed)
            int exitCode = 0;
            if (m_pid > 0) {
                int status = 0;
                waitpid(m_pid, &status, WNOHANG);
                if (WIFEXITED(status)) exitCode = WEXITSTATUS(status);
            }
            cleanup();
            emit finished(exitCode);
            break;
        } else {
            // EOF
            cleanup();
            emit finished(0);
            break;
        }
    }
}

void PtyProcess::write(const QByteArray& data) {
    if (m_masterFd >= 0 && !data.isEmpty()) {
        ::write(m_masterFd, data.constData(), static_cast<size_t>(data.size()));
    }
}

void PtyProcess::resize(int rows, int cols) {
    m_rows = rows > 0 ? rows : 24;
    m_cols = cols > 0 ? cols : 80;

    if (m_masterFd >= 0) {
        struct winsize ws;
        ws.ws_row = static_cast<unsigned short>(m_rows);
        ws.ws_col = static_cast<unsigned short>(m_cols);
        ws.ws_xpixel = 0;
        ws.ws_ypixel = 0;
        ioctl(m_masterFd, TIOCSWINSZ, &ws);
    }
}

void PtyProcess::terminate() {
    if (m_pid > 0) {
        ::kill(m_pid, SIGTERM);
    }
}

void PtyProcess::kill() {
    if (m_pid > 0) {
        ::kill(m_pid, SIGKILL);
    }
}

bool PtyProcess::isRunning() const {
    if (m_pid <= 0) return false;
    int status;
    pid_t res = waitpid(m_pid, &status, WNOHANG);
    return (res == 0);
}

qint64 PtyProcess::processId() const {
    return m_pid;
}

void PtyProcess::cleanup() {
    if (m_readNotifier) {
        m_readNotifier->setEnabled(false);
        m_readNotifier->deleteLater();
        m_readNotifier = nullptr;
    }
    if (m_masterFd >= 0) {
        close(m_masterFd);
        m_masterFd = -1;
    }
    if (m_pid > 0) {
        int status;
        waitpid(m_pid, &status, WNOHANG);
        m_pid = -1;
    }
}

#else

// Windows implementation
bool PtyProcess::start(const QString& program, const QStringList& arguments, int rows, int cols) {
    cleanup();
    m_rows = rows > 0 ? rows : 24;
    m_cols = cols > 0 ? cols : 80;

    m_winProcess = new QProcess(this);
    m_winProcess->setProcessEnvironment(m_environment);
    if (!m_workingDirectory.isEmpty()) {
        m_winProcess->setWorkingDirectory(m_workingDirectory);
    }
    connect(m_winProcess, &QProcess::readyReadStandardOutput, this, &PtyProcess::onWinProcessReadyRead);
    connect(m_winProcess, &QProcess::readyReadStandardError, this, &PtyProcess::onWinProcessReadyRead);
    connect(m_winProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &PtyProcess::onWinProcessFinished);
    connect(m_winProcess, &QProcess::errorOccurred, this, &PtyProcess::onWinProcessError);

    m_winProcess->start(program, arguments);
    return m_winProcess->waitForStarted(3000);
}

void PtyProcess::onWinProcessReadyRead() {
    if (!m_winProcess) return;
    QByteArray out = m_winProcess->readAllStandardOutput();
    if (!out.isEmpty()) emit readyRead(out);
    QByteArray err = m_winProcess->readAllStandardError();
    if (!err.isEmpty()) emit readyRead(err);
}

void PtyProcess::onWinProcessFinished(int exitCode) {
    emit finished(exitCode);
}

void PtyProcess::onWinProcessError(QProcess::ProcessError error) {
    Q_UNUSED(error);
    if (m_winProcess) {
        emit errorOccurred(m_winProcess->errorString());
    }
}

void PtyProcess::write(const QByteArray& data) {
    if (m_winProcess && m_winProcess->state() == QProcess::Running) {
        m_winProcess->write(data);
    }
}

void PtyProcess::resize(int rows, int cols) {
    m_rows = rows > 0 ? rows : 24;
    m_cols = cols > 0 ? cols : 80;
    // On Windows, if ConPTY is used, ResizePseudoConsole can be hooked here.
}

void PtyProcess::terminate() {
    if (m_winProcess) m_winProcess->terminate();
}

void PtyProcess::kill() {
    if (m_winProcess) m_winProcess->kill();
}

bool PtyProcess::isRunning() const {
    return m_winProcess && (m_winProcess->state() == QProcess::Running);
}

qint64 PtyProcess::processId() const {
    return m_winProcess ? m_winProcess->processId() : -1;
}

void PtyProcess::cleanup() {
    if (m_winProcess) {
        m_winProcess->disconnect();
        m_winProcess->kill();
        m_winProcess->waitForFinished(500);
        delete m_winProcess;
        m_winProcess = nullptr;
    }
}

#endif

} // namespace NiceTerm

#include "moc_PtyProcess.cpp"

