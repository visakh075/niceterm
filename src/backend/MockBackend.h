#ifndef NICETERM_MOCKBACKEND_H
#define NICETERM_MOCKBACKEND_H

#include "ITerminalBackend.h"
#include <QTimer>

namespace NiceTerm {

class MockBackend : public ITerminalBackend {
    Q_OBJECT
public:
    explicit MockBackend(QObject* parent = nullptr);
    ~MockBackend() override = default;

    void connectSession(const SessionConfig& config) override;
    void disconnectSession() override;
    void writeData(const QByteArray& data) override;
    void resizePty(int rows, int cols) override;
    bool isConnected() const override;
    QString statusString() const override;

private slots:
    void handleInput(const QByteArray& data);

private:
    void sendPrompt();
    void processCommand(const QString& cmd);

    bool m_connected = false;
    SessionConfig m_config;
    QByteArray m_inputBuffer;
    int m_rows = 24;
    int m_cols = 80;
};

} // namespace NiceTerm

#endif // NICETERM_MOCKBACKEND_H

