#ifndef NICETERM_SESSIONLOGGER_H
#define NICETERM_SESSIONLOGGER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QFile>
#include <QDateTime>
#include <QMap>
#include <memory>

namespace NiceTerm {

enum class LogMode {
    Plain,       // Strip ANSI escape sequences
    Raw,         // Direct bytes
    Timestamped  // Add timestamps per line
};

struct LogSink {
    QString sinkId;
    QString filePath;
    LogMode mode = LogMode::Plain;
    bool append = true;
    bool isPaused = false;
    qint64 bytesWritten = 0;
    QString timestampLineBuffer;
    std::unique_ptr<QFile> file;
};

class SessionLogger : public QObject {
    Q_OBJECT
public:
    explicit SessionLogger(QObject* parent = nullptr);
    ~SessionLogger() override;

    bool startLogging(const QString& filePath, LogMode mode = LogMode::Plain, bool append = true, const QString& sinkId = "default");
    void stopLogging(const QString& sinkId = QString()); // empty string stops all sinks
    void pauseLogging(const QString& sinkId = QString());
    void resumeLogging(const QString& sinkId = QString());

    bool isLogging(const QString& sinkId = QString()) const; // empty checks if any sink is active
    bool isPaused(const QString& sinkId = QString()) const;
    QString currentFilePath(const QString& sinkId = "default") const;
    qint64 bytesWritten(const QString& sinkId = "default") const;
    LogMode mode(const QString& sinkId = "default") const;
    QStringList activeSinkIds() const;

    void logData(const QByteArray& data);

    static QString stripAnsiCodes(const QString& text);
    static QString generateLogFilename(const QString& pattern, const QString& sessionName, const QString& host);

signals:
    void loggingStarted(const QString& filePath);
    void loggingStopped();
    void loggingPaused(bool paused);
    void loggingError(const QString& error);

private:
    void writeToSink(LogSink* sink, const QByteArray& data);

    QMap<QString, std::shared_ptr<LogSink>> m_sinks;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONLOGGER_H
