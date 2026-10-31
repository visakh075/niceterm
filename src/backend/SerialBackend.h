#ifndef NICETERM_SERIALBACKEND_H
#define NICETERM_SERIALBACKEND_H

#include "ITerminalBackend.h"

namespace NiceTerm {

class SerialBackend : public ITerminalBackend {
    Q_OBJECT
public:
    explicit SerialBackend(QObject* parent = nullptr);
    ~SerialBackend() override;

    void connectSession(const SessionConfig& config) override;
    void disconnectSession() override;
    void writeData(const QByteArray& data) override;
    void resizePty(int rows, int cols) override;
    bool isConnected() const override;
    QString statusString() const override;

private:
    SessionConfig m_config;
    bool m_connected = false;
};

} // namespace NiceTerm

#endif // NICETERM_SERIALBACKEND_H

