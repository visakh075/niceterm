#include "AppLogger.h"
#include "AppConfig.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>
#include <QtGlobal>

#include <csignal>
#include <cstdlib>
#include <exception>

#ifdef Q_OS_WIN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <fcntl.h>
#ifdef __GLIBC__
#include <execinfo.h>
#endif
#endif

namespace NiceTerm {

namespace {

constexpr qint64 kMaxLogSizeBytes = 5 * 1024 * 1024; // 5 MB

QMutex s_logMutex;
QString s_logFilePath;
QByteArray s_logPathUtf8;

const char* levelLabel(QtMsgType type) {
    switch (type) {
    case QtDebugMsg:    return "DEBUG";
    case QtInfoMsg:     return "INFO";
    case QtWarningMsg:  return "WARN";
    case QtCriticalMsg: return "CRIT";
    case QtFatalMsg:    return "FATAL";
    }
    return "LOG";
}

void rotateIfNeeded(const QString& path) {
    QFileInfo fi(path);
    if (fi.exists() && fi.size() >= kMaxLogSizeBytes) {
        QString backup = path + ".1";
        QFile::remove(backup);
        QFile::rename(path, backup);
    }
}

void writeLogLine(const QString& line) {
    QMutexLocker locker(&s_logMutex);
    if (s_logFilePath.isEmpty()) return;

    rotateIfNeeded(s_logFilePath);
    QFile f(s_logFilePath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << line << '\n';
        ts.flush();
    }
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
    QString ts = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    QString loc;
    if (ctx.file && ctx.line > 0) {
        loc = QString(" (%1:%2)").arg(QFileInfo(QString::fromUtf8(ctx.file)).fileName()).arg(ctx.line);
    }
    QString line = QString("[%1] [%2] %3%4").arg(ts, levelLabel(type), msg, loc);
    writeLogLine(line);

    // Mirror warnings/errors to stderr as well
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        QByteArray utf8 = line.toUtf8();
        fprintf(stderr, "%s\n", utf8.constData());
        fflush(stderr);
    }
    if (type == QtFatalMsg) {
        abort();
    }
}

#ifndef Q_OS_WIN
void writeRaw(int fd, const char* s) {
    if (fd < 0 || !s) return;
    size_t len = 0;
    while (s[len] != '\0') ++len;
    if (len > 0) {
        ssize_t unused = ::write(fd, s, len);
        (void)unused;
    }
}

void crashSignalHandler(int sig) {
    int fd = -1;
    if (!s_logPathUtf8.isEmpty()) {
        fd = ::open(s_logPathUtf8.constData(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
    if (fd >= 0) {
        writeRaw(fd, "\n=== CRASH SIGNAL RECEIVED ===\nSignal: ");
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "%d\n", sig);
        if (n > 0) {
            ssize_t unused = ::write(fd, buf, static_cast<size_t>(n));
            (void)unused;
        }
#ifdef __GLIBC__
        void* frames[64];
        int count = ::backtrace(frames, 64);
        writeRaw(fd, "Backtrace:\n");
        ::backtrace_symbols_fd(frames, count, fd);
#endif
        writeRaw(fd, "=== END CRASH ===\n");
        ::close(fd);
    }

    // Re-raise with default handler so OS exit code / core dump behaves normally
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
#else
LONG WINAPI windowsExceptionHandler(EXCEPTION_POINTERS* info) {
    if (!s_logPathUtf8.isEmpty()) {
        int fd = ::_open(s_logPathUtf8.constData(), _O_WRONLY | _O_CREAT | _O_APPEND, 0644);
        if (fd >= 0) {
            char buf[256];
            DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
            void* addr = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionAddress : nullptr;
            int n = snprintf(buf, sizeof(buf),
                             "\n=== CRASH EXCEPTION ===\nCode: 0x%08lX Address: %p\n=== END CRASH ===\n",
                             static_cast<unsigned long>(code), addr);
            if (n > 0) {
                ::_write(fd, buf, static_cast<unsigned int>(n));
            }
            ::_close(fd);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void terminateHandler() {
    QString msg = "Uncaught C++ exception triggered std::terminate()";
    try {
        auto ex = std::current_exception();
        if (ex) {
            std::rethrow_exception(ex);
        }
    } catch (const std::exception& e) {
        msg = QString("Uncaught C++ exception: %1").arg(QString::fromUtf8(e.what()));
    } catch (...) {
        msg = "Uncaught unknown C++ exception";
    }
    writeLogLine(QString("[%1] [FATAL] %2")
        .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"), msg));
    std::abort();
}

} // namespace

void AppLogger::install(const QString& logFilePath) {
    QString path = logFilePath;
    if (path.isEmpty()) {
        QString logsDir = AppConfig::defaultLogsDirectory();
        QDir().mkpath(logsDir);
        path = logsDir + "/niceterm.log";
    } else {
        QDir().mkpath(QFileInfo(path).absolutePath());
    }

    {
        QMutexLocker locker(&s_logMutex);
        s_logFilePath = path;
        s_logPathUtf8 = path.toUtf8();
    }

    qInstallMessageHandler(qtMessageHandler);
    std::set_terminate(terminateHandler);

#ifndef Q_OS_WIN
    struct sigaction sa {};
    sa.sa_handler = crashSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESETHAND;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
    sigaction(SIGFPE,  &sa, nullptr);
    sigaction(SIGILL,  &sa, nullptr);
    sigaction(SIGBUS,  &sa, nullptr);
#else
    SetUnhandledExceptionFilter(windowsExceptionHandler);
#endif

    writeLogLine(QString("[%1] [INFO] NiceTerm started (log initialized)").arg(
        QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz")));
}

QString AppLogger::logFilePath() {
    QMutexLocker locker(&s_logMutex);
    return s_logFilePath;
}

} // namespace NiceTerm
