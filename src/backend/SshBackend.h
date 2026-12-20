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

    // Live ControlMaster mux port forwarding (Linux/macOS)
    bool supportsMuxForwarding() const;
    bool addPortForward(const QString& type, const QString& spec, QString* errorOut = nullptr);
    bool cancelPortForward(const QString& type, const QString& spec, QString* errorOut = nullptr);
    QStringList activeLocalForwards() const { return m_activeLocalForwards; }
    QStringList activeRemoteForwards() const { return m_activeRemoteForwards; }
    QStringList activeDynamicForwards() const { return m_activeDynamicForwards; }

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
    QString m_muxSshExe;
    QStringList m_muxBaseArgs;
    QString m_muxTarget;
    QStringList m_activeLocalForwards;
    QStringList m_activeRemoteForwards;
    QStringList m_activeDynamicForwards;
    QString m_recentOutputBuffer;
};

} // namespace NiceTerm

#endif // NICETERM_SSHBACKEND_H

