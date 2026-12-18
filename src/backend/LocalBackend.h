#ifndef NICETERM_LOCALBACKEND_H
#define NICETERM_LOCALBACKEND_H

#include "ITerminalBackend.h"
#include "PtyProcess.h"

namespace NiceTerm {

class LocalBackend : public ITerminalBackend {
    Q_OBJECT
public:
    explicit LocalBackend(QObject* parent = nullptr);
    ~LocalBackend() override;

    void connectSession(const SessionConfig& config) override;
    void disconnectSession() override;
    void writeData(const QByteArray& data) override;
    void resizePty(int rows, int cols) override;
    bool isConnected() const override;
    QString statusString() const override;

    static QString defaultShell();
    static QStringList availableShells();

private slots:
    void onPtyReadyRead(const QByteArray& data);
    void onPtyFinished(int exitCode);
    void onPtyError(const QString& error);

private:
    void sendInitialCommandIfPending();

    SessionConfig m_config;
    PtyProcess* m_pty = nullptr;
    bool m_connected = false;
    bool m_initialCommandSent = false;
    int m_rows = 24;
    int m_cols = 80;
    QString m_actualShell;
};

} // namespace NiceTerm

#endif // NICETERM_LOCALBACKEND_H

