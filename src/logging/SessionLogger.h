#ifndef NICETERM_SESSIONLOGGER_H
#define NICETERM_SESSIONLOGGER_H

#include <QObject>
#include <QString>
#include <QFile>
#include <QDateTime>

namespace NiceTerm {

enum class LogMode {
    Plain,       // Strip ANSI escape sequences
    Raw,         // Direct bytes
    Timestamped  // Add timestamps per line
};

class SessionLogger : public QObject {
    Q_OBJECT
public:
    explicit SessionLogger(QObject* parent = nullptr);
    ~SessionLogger() override;

    bool startLogging(const QString& filePath, LogMode mode = LogMode::Plain, bool append = true);
    void stopLogging();
    void pauseLogging();
    void resumeLogging();

    bool isLogging() const;
    bool isPaused() const;
    QString currentFilePath() const;
    qint64 bytesWritten() const;
    LogMode mode() const;

    void logData(const QByteArray& data);

    static QString stripAnsiCodes(const QString& text);
    static QString generateLogFilename(const QString& pattern, const QString& sessionName, const QString& host);

signals:
    void loggingStarted(const QString& filePath);
    void loggingStopped();
    void loggingPaused(bool paused);
    void loggingError(const QString& error);

private:
    void writeFormatted(const QString& text);

    QFile m_file;
    LogMode m_mode = LogMode::Plain;
    bool m_isLogging = false;
    bool m_isPaused = false;
    qint64 m_bytesWritten = 0;
    QString m_filePath;
    QString m_timestampLineBuffer;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONLOGGER_H

