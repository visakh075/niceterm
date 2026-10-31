#ifndef NICETERM_SSHBACKEND_H
#define NICETERM_SSHBACKEND_H

#include "ITerminalBackend.h"
#include "PtyProcess.h"

namespace NiceTerm {

class SshBackend : public ITerminalBackend {
    Q_OBJECT
public:
    explicit SshBackend(QObject* parent = nullptr);
    ~SshBackend() override;

    void connectSession(const SessionConfig& config) override;
    void disconnectSession() override;
    void writeData(const QByteArray& data) override;
    void resizePty(int rows, int cols) override;
    bool isConnected() const override;
    QString statusString() const override;

private slots:
    void onPtyReadyRead(const QByteArray& data);
    void onPtyFinished(int exitCode);
    void onPtyError(const QString& error);

private:
    void checkAuthPrompt(const QString& text);

    PtyProcess* m_pty = nullptr;
    SessionConfig m_config;
    bool m_connected = false;
    int m_rows = 24;
    int m_cols = 80;
};

} // namespace NiceTerm

#endif // NICETERM_SSHBACKEND_H

