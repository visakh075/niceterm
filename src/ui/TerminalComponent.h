#ifndef NICETERM_TERMINALCOMPONENT_H
#define NICETERM_TERMINALCOMPONENT_H

#include <QWidget>
#include <QStringList>
#include "../terminal/TerminalWidget.h"
#include "../backend/ITerminalBackend.h"
#include "../logging/SessionLogger.h"
#include "../core/SessionConfig.h"

namespace NiceTerm {

/**
 * Reusable, chrome-free terminal component combining TerminalWidget,
 * ITerminalBackend (SSH/Local/Serial/Mock), SessionLogger, and 2FA/SSH-key
 * authentication handling.
 */
class TerminalComponent : public QWidget {
    Q_OBJECT
public:
    explicit TerminalComponent(const SessionConfig& config = SessionConfig(), QWidget* parent = nullptr);
    ~TerminalComponent() override;

    TerminalWidget* terminalWidget() const { return m_terminalWidget; }
    ITerminalBackend* backend() const { return m_backend; }
    SessionLogger* logger() const { return m_logger; }
    SessionConfig config() const { return m_config; }

    void setSessionConfig(const SessionConfig& config);
    void setUseGlobalConfig(bool enabled);
    bool useGlobalConfig() const { return m_useGlobalConfig; }
    void setAskpassBinary(const QString& path);
    void setHandleAuthPrompts(bool enabled) { m_handleAuthPrompts = enabled; }
    bool handleAuthPrompts() const { return m_handleAuthPrompts; }

    // Session lifecycle
    void connectSession();
    void disconnectSession();
    void reconnect();
    bool isConnected() const;
    QString statusString() const;
    void sendData(const QByteArray& data);

    // Theme & display
    void applyTheme();

    // Logging controls
    void toggleLogging();
    void startLoggingWithDialog();
    bool startLogging(const QString& filePath, LogMode mode = LogMode::Plain, bool append = true, const QString& sinkId = "individual");
    void stopLogging(const QString& sinkId = "individual");
    void pauseLogging(const QString& sinkId = "individual");
    void resumeLogging(const QString& sinkId = "individual");
    bool isLogging(const QString& sinkId = QString()) const;
    bool isPaused(const QString& sinkId = QString()) const;
    QString currentLogFile(const QString& sinkId = "individual") const;
    qint64 logBytesWritten(const QString& sinkId = "individual") const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void connected();
    void firstOutputReceived();
    void disconnected(const QString& reason);
    void errorOccurred(const QString& error);
    void authPromptDetected(const QString& prompt, bool isTwoFactor);

    void titleChanged(const QString& title);
    void currentDirectoryChanged(const QString& path);
    void textCopied(const QString& summary);
    void contextMenuRequested(QMenu* menu);

    void loggingStarted(const QString& filePath);
    void loggingStopped();
    void loggingStateChanged(bool active);
    void loggingError(const QString& error);

    void filesDropped(const QStringList& localFiles);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onBackendDataReceived(const QByteArray& data);
    void onTerminalSendData(const QByteArray& data);
    void onTerminalResized(int rows, int cols);
    void onBackendConnected();
    void onBackendDisconnected(const QString& reason);
    void onBackendError(const QString& error);
    void onLoggingStarted(const QString& filePath);
    void onLoggingStopped();
    void onAuthPromptDetected(const QString& prompt, bool isTwoFactor);

private:
    void setupBackend();
    QString resolveLogDirectory() const;
    QString resolveLogPattern() const;
    LogMode resolveLogMode() const;
    bool resolveLogAppend() const;
    bool resolveAutoLog() const;
    QString resolveLogTarget() const;
    QString lookupSessionSecret(bool isTwoFactor) const;

    SessionConfig m_config;
    TerminalWidget* m_terminalWidget = nullptr;
    ITerminalBackend* m_backend = nullptr;
    SessionLogger* m_logger = nullptr;

    bool m_useGlobalConfig = true;
    bool m_handleAuthPrompts = true;
    bool m_hasReceivedOutput = false;
    QString m_askpassBinary;
};

} // namespace NiceTerm

#endif // NICETERM_TERMINALCOMPONENT_H
