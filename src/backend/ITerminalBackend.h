#ifndef NICETERM_ITERMINALBACKEND_H
#define NICETERM_ITERMINALBACKEND_H

#include "../core/SessionConfig.h"
#include <QObject>
#include <QByteArray>

namespace NiceTerm {

class ITerminalBackend : public QObject {
    Q_OBJECT
public:
    explicit ITerminalBackend(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~ITerminalBackend() = default;

    virtual void connectSession(const SessionConfig& config) = 0;
    virtual void disconnectSession() = 0;
    virtual void writeData(const QByteArray& data) = 0;
    virtual void resizePty(int rows, int cols) = 0;
    virtual bool isConnected() const = 0;
    virtual QString statusString() const = 0;

signals:
    void dataReceived(const QByteArray& data);
    void authPromptDetected(const QString& prompt, bool isTwoFactor);
    void connected();
    void disconnected(const QString& reason);
    void errorOccurred(const QString& error);
};

} // namespace NiceTerm

#endif // NICETERM_ITERMINALBACKEND_H

