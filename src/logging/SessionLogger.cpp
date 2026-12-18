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

bool SessionLogger::startLogging(const QString& filePath, LogMode mode, bool append, const QString& sinkId) {
    QString id = sinkId.isEmpty() ? "default" : sinkId;

    if (m_sinks.contains(id)) {
        stopLogging(id);
    }

    QFileInfo fileInfo(filePath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    auto sink = std::make_shared<LogSink>();
    sink->sinkId = id;
    sink->filePath = filePath;
    sink->mode = mode;
    sink->append = append;
    sink->isPaused = false;
    sink->bytesWritten = 0;
    sink->timestampLineBuffer.clear();
    sink->file = std::make_unique<QFile>(filePath);

    QIODevice::OpenMode flags = QIODevice::WriteOnly;
    if (append) {
        flags |= QIODevice::Append;
    } else {
        flags |= QIODevice::Truncate;
    }

    if (!sink->file->open(flags)) {
        QString err = QString("Failed to open log file (%1): %2").arg(filePath, sink->file->errorString());
        qWarning().noquote() << "[SessionLogger]" << err;
        emit loggingError(err);
        return false;
    }

    QString modeStr = (mode == LogMode::Raw) ? "Raw" : (mode == LogMode::Timestamped ? "Timestamped" : "Plain");
    qInfo().noquote() << QString("[SessionLogger] Started logging (%1, mode=%2, append=%3) -> %4")
                             .arg(id, modeStr, append ? "true" : "false", filePath);
    m_sinks.insert(id, sink);
    emit loggingStarted(filePath);
    return true;
}

void SessionLogger::stopLogging(const QString& sinkId) {
    if (m_sinks.isEmpty()) return;

    if (sinkId.isEmpty()) {
        // Stop all sinks
        for (auto it = m_sinks.begin(); it != m_sinks.end(); ++it) {
            auto sink = it.value();
            if (sink && sink->file && sink->file->isOpen()) {
                if (!sink->timestampLineBuffer.isEmpty()) {
                    QString line = QString("[%1] %2\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"), sink->timestampLineBuffer);
                    QByteArray utf8 = line.toUtf8();
                    sink->file->write(utf8);
                    sink->bytesWritten += utf8.size();
                    sink->timestampLineBuffer.clear();
                }
                sink->file->flush();
                sink->file->close();
                qInfo().noquote() << QString("[SessionLogger] Stopped logging (%1, %2 bytes) -> %3")
                                         .arg(sink->sinkId)
                                         .arg(sink->bytesWritten)
                                         .arg(sink->filePath);
            }
        }
        m_sinks.clear();
        emit loggingStopped();
    } else if (m_sinks.contains(sinkId)) {
        auto sink = m_sinks.take(sinkId);
        if (sink && sink->file && sink->file->isOpen()) {
            if (!sink->timestampLineBuffer.isEmpty()) {
                QString line = QString("[%1] %2\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"), sink->timestampLineBuffer);
                QByteArray utf8 = line.toUtf8();
                sink->file->write(utf8);
                sink->bytesWritten += utf8.size();
                sink->timestampLineBuffer.clear();
            }
            sink->file->flush();
            sink->file->close();
            qInfo().noquote() << QString("[SessionLogger] Stopped logging (%1, %2 bytes) -> %3")
                                     .arg(sink->sinkId)
                                     .arg(sink->bytesWritten)
                                     .arg(sink->filePath);
        }
        if (m_sinks.isEmpty()) {
            emit loggingStopped();
        }
    }
}

void SessionLogger::pauseLogging(const QString& sinkId) {
    if (sinkId.isEmpty()) {
        for (auto& sink : m_sinks) {
            if (sink) sink->isPaused = true;
        }
        qInfo().noquote() << "[SessionLogger] Paused all logging sinks";
        emit loggingPaused(true);
    } else if (m_sinks.contains(sinkId)) {
        m_sinks[sinkId]->isPaused = true;
        qInfo().noquote() << QString("[SessionLogger] Paused logging (%1) -> %2")
                                 .arg(sinkId, m_sinks[sinkId]->filePath);
        emit loggingPaused(true);
    }
}

void SessionLogger::resumeLogging(const QString& sinkId) {
    if (sinkId.isEmpty()) {
        for (auto& sink : m_sinks) {
            if (sink) sink->isPaused = false;
        }
        qInfo().noquote() << "[SessionLogger] Resumed all logging sinks";
        emit loggingPaused(false);
    } else if (m_sinks.contains(sinkId)) {
        m_sinks[sinkId]->isPaused = false;
        qInfo().noquote() << QString("[SessionLogger] Resumed logging (%1) -> %2")
                                 .arg(sinkId, m_sinks[sinkId]->filePath);
        emit loggingPaused(false);
    }
}

bool SessionLogger::isLogging(const QString& sinkId) const {
    if (sinkId.isEmpty()) {
        return !m_sinks.isEmpty();
    }
    return m_sinks.contains(sinkId);
}

bool SessionLogger::isPaused(const QString& sinkId) const {
    if (sinkId.isEmpty()) {
        if (m_sinks.isEmpty()) return false;
        for (auto& sink : m_sinks) {
            if (sink && !sink->isPaused) return false;
        }
        return true;
    }
    return m_sinks.contains(sinkId) && m_sinks[sinkId]->isPaused;
}

QString SessionLogger::currentFilePath(const QString& sinkId) const {
    if (sinkId.isEmpty()) {
        return m_sinks.isEmpty() ? QString() : m_sinks.first()->filePath;
    }
    if (m_sinks.contains(sinkId)) {
        return m_sinks[sinkId]->filePath;
    }
    return QString();
}

qint64 SessionLogger::bytesWritten(const QString& sinkId) const {
    if (sinkId.isEmpty()) {
        qint64 total = 0;
        for (const auto& sink : m_sinks) {
            if (sink) total += sink->bytesWritten;
        }
        return total;
    }
    if (m_sinks.contains(sinkId)) {
        return m_sinks[sinkId]->bytesWritten;
    }
    return 0;
}

LogMode SessionLogger::mode(const QString& sinkId) const {
    QString id = sinkId.isEmpty() ? "default" : sinkId;
    if (m_sinks.contains(id)) {
        return m_sinks[id]->mode;
    }
    return LogMode::Plain;
}

QStringList SessionLogger::activeSinkIds() const {
    return m_sinks.keys();
}

void SessionLogger::logData(const QByteArray& data) {
    if (m_sinks.isEmpty() || data.isEmpty()) {
        return;
    }

    for (auto it = m_sinks.begin(); it != m_sinks.end(); ++it) {
        auto sink = it.value();
        if (sink && !sink->isPaused && sink->file && sink->file->isOpen()) {
            writeToSink(sink.get(), data);
        }
    }
}

void SessionLogger::writeToSink(LogSink* sink, const QByteArray& data) {
    if (!sink || !sink->file || !sink->file->isOpen()) return;

    if (sink->mode == LogMode::Raw) {
        qint64 written = sink->file->write(data);
        if (written > 0) {
            sink->bytesWritten += written;
            sink->file->flush();
        }
        return;
    }

    QString text = QString::fromUtf8(data);
    if (sink->mode == LogMode::Plain) {
        QString cleaned = stripAnsiCodes(text);
        QByteArray utf8 = cleaned.toUtf8();
        qint64 written = sink->file->write(utf8);
        if (written > 0) {
            sink->bytesWritten += written;
            sink->file->flush();
        }
    } else if (sink->mode == LogMode::Timestamped) {
        QString cleaned = stripAnsiCodes(text);
        for (int i = 0; i < cleaned.size(); ++i) {
            QChar c = cleaned[i];
            if (c == '\n') {
                QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
                QString formatted = QString("[%1] %2\n").arg(timestamp, sink->timestampLineBuffer);
                QByteArray utf8 = formatted.toUtf8();
                qint64 written = sink->file->write(utf8);
                if (written > 0) {
                    sink->bytesWritten += written;
                }
                sink->timestampLineBuffer.clear();
            } else if (c != '\r') {
                sink->timestampLineBuffer.append(c);
            }
        }
        sink->file->flush();
    }
}

QString SessionLogger::stripAnsiCodes(const QString& text) {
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
    filename.replace("%M", now.toString("MM"));
    filename.replace("%d", now.toString("dd"));
    filename.replace("%D", now.toString("dd"));
    filename.replace("%H", now.toString("hh"));
    filename.replace("%h", now.toString("hh"));
    filename.replace("%s", now.toString("ss"));
    filename.replace("%S", now.toString("ss"));

    QString cleanSession = sessionName;
    cleanSession.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    QString cleanHost = host;
    cleanHost.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");

    filename.replace("{session}", cleanSession.isEmpty() ? "session" : cleanSession);
    filename.replace("%n", cleanSession.isEmpty() ? "session" : cleanSession);
    filename.replace("{host}", cleanHost.isEmpty() ? "host" : cleanHost);

    return filename;
}

} // namespace NiceTerm
