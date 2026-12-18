#ifndef NICETERM_SSHBACKEND_H
#define NICETERM_SSHBACKEND_H

#include "ITerminalBackend.h"
#include "PtyProcess.h"
#include "../core/EmbeddedKeyMaterializer.h"
#include "../core/ProxyJumpResolver.h"
#include <QElapsedTimer>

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

    void setUseGlobalConfig(bool enabled) { m_useGlobalConfig = enabled; }
    void setAskpassBinary(const QString& path) { m_askpassBinary = path; }

private slots:
    void onPtyReadyRead(const QByteArray& data);
    void onPtyFinished(int exitCode);
    void onPtyError(const QString& error);

private:
    void checkAuthPrompt(const QString& text);

    PtyProcess* m_pty = nullptr;
    EmbeddedKeyMaterializer* m_keyMaterializer = nullptr;
    ProxyJumpResolver* m_proxyJumpResolver = nullptr;
    SessionConfig m_config;
    bool m_connected = false;
    int m_rows = 24;
    int m_cols = 80;
    bool m_useGlobalConfig = true;
    QString m_askpassBinary;
    QElapsedTimer m_authTimer;
    qint64 m_lastTwoFaMs = -15000;
    qint64 m_lastPassMs = -5000;
};

} // namespace NiceTerm

#endif // NICETERM_SSHBACKEND_H

