#include "SessionLogger.h"
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QDebug>

namespace NiceTerm {

SessionLogger::SessionLogger(QObject* parent) : QObject(parent) {}

SessionLogger::~SessionLogger() {
    stopLogging();
}

bool SessionLogger::startLogging(const QString& filePath, LogMode mode, bool append) {
    if (m_isLogging) {
        stopLogging();
    }

    m_filePath = filePath;
    m_mode = mode;
    m_isPaused = false;
    m_bytesWritten = 0;
    m_timestampLineBuffer.clear();

    QFileInfo fileInfo(filePath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    m_file.setFileName(filePath);
    QIODevice::OpenMode flags = QIODevice::WriteOnly;
    if (append) {
        flags |= QIODevice::Append;
    } else {
        flags |= QIODevice::Truncate;
    }

    if (!m_file.open(flags)) {
        emit loggingError(QString("Failed to open log file: %1").arg(m_file.errorString()));
        return false;
    }

    m_isLogging = true;
    emit loggingStarted(filePath);
    return true;
}

void SessionLogger::stopLogging() {
    if (!m_isLogging) return;

    if (!m_timestampLineBuffer.isEmpty()) {
        QString line = QString("[%1] %2\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"), m_timestampLineBuffer);
        QByteArray utf8 = line.toUtf8();
        m_file.write(utf8);
        m_bytesWritten += utf8.size();
        m_timestampLineBuffer.clear();
    }

    if (m_file.isOpen()) {
        m_file.flush();
        m_file.close();
    }

    m_isLogging = false;
    m_isPaused = false;
    emit loggingStopped();
}

void SessionLogger::pauseLogging() {
    if (m_isLogging && !m_isPaused) {
        m_isPaused = true;
        emit loggingPaused(true);
    }
}

void SessionLogger::resumeLogging() {
    if (m_isLogging && m_isPaused) {
        m_isPaused = false;
        emit loggingPaused(false);
    }
}

bool SessionLogger::isLogging() const {
    return m_isLogging;
}

bool SessionLogger::isPaused() const {
    return m_isPaused;
}

QString SessionLogger::currentFilePath() const {
    return m_filePath;
}

qint64 SessionLogger::bytesWritten() const {
    return m_bytesWritten;
}

LogMode SessionLogger::mode() const {
    return m_mode;
}

void SessionLogger::logData(const QByteArray& data) {
    if (!m_isLogging || m_isPaused || data.isEmpty() || !m_file.isOpen()) {
        return;
    }

    if (m_mode == LogMode::Raw) {
        qint64 written = m_file.write(data);
        if (written > 0) {
            m_bytesWritten += written;
            m_file.flush();
        }
        return;
    }

    QString text = QString::fromUtf8(data);
    if (m_mode == LogMode::Plain) {
        QString cleaned = stripAnsiCodes(text);
        QByteArray utf8 = cleaned.toUtf8();
        qint64 written = m_file.write(utf8);
        if (written > 0) {
            m_bytesWritten += written;
            m_file.flush();
        }
    } else if (m_mode == LogMode::Timestamped) {
        QString cleaned = stripAnsiCodes(text);
        for (int i = 0; i < cleaned.size(); ++i) {
            QChar c = cleaned[i];
            if (c == '\n') {
                QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
                QString formatted = QString("[%1] %2\n").arg(timestamp, m_timestampLineBuffer);
                QByteArray utf8 = formatted.toUtf8();
                qint64 written = m_file.write(utf8);
                if (written > 0) {
                    m_bytesWritten += written;
                }
                m_timestampLineBuffer.clear();
            } else if (c != '\r') {
                m_timestampLineBuffer.append(c);
            }
        }
        m_file.flush();
    }
}

QString SessionLogger::stripAnsiCodes(const QString& text) {
    // Regular expression matching ANSI escape sequences:
    // CSI sequences: \x1b\[[0-9;?]*[a-zA-Z]
    // OSC sequences: \x1b\][^\x07\x1b]*(\x07|\x1b\\)
    // Other 2-char escapes: \x1b[()#][0-9a-zA-Z]
    static const QRegularExpression ansiRegex(
        "\x1B(?:\\[[0-?]*[ -/]*[@-~]|\\][^\x07\x1B]*(?:\x07|\x1B\\\\)|[()#][0-9a-zA-Z]|[@-Z\\\\-_])");
    return QString(text).remove(ansiRegex);
}

QString SessionLogger::generateLogFilename(const QString& pattern, const QString& sessionName, const QString& host) {
    QDateTime now = QDateTime::currentDateTime();
    QString filename = pattern;

    if (filename.isEmpty()) {
        filename = "%Y%m%d_%H%M%S_{session}.log";
    }

    filename.replace("%Y", now.toString("yyyy"));
    filename.replace("%m", now.toString("MM"));
    filename.replace("%d", now.toString("dd"));
    filename.replace("%H", now.toString("hh"));
    filename.replace("%M", now.toString("mm"));
    filename.replace("%S", now.toString("ss"));

    QString cleanSession = sessionName;
    cleanSession.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    QString cleanHost = host;
    cleanHost.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");

    filename.replace("{session}", cleanSession.isEmpty() ? "session" : cleanSession);
    filename.replace("{host}", cleanHost.isEmpty() ? "host" : cleanHost);

    return filename;
}

} // namespace NiceTerm

