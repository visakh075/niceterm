#ifndef NICETERM_SERIALBACKEND_H
#define NICETERM_SERIALBACKEND_H

#include "ITerminalBackend.h"
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QPointer>
#include <QTimer>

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

    // Serial specific hardware controls
    void sendBreak(int durationMs = 250);
    void setDtr(bool set);
    void setRts(bool set);
    bool isDtr() const;
    bool isRts() const;
    QSerialPort::PinoutSignals pinoutSignals() const;

    // Helper utilities
    static QList<QSerialPortInfo> availablePorts();
    static QSerialPort::BaudRate parseBaudRate(int baud);
    static QSerialPort::DataBits parseDataBits(int bits);
    static QSerialPort::Parity parseParity(const QString& parity);
    static QSerialPort::StopBits parseStopBits(const QString& stopBits);
    static QSerialPort::FlowControl parseFlowControl(const QString& flowControl);

private slots:
    void onReadyRead();
    void onErrorOccurred(QSerialPort::SerialPortError error);

private:
    SessionConfig m_config;
    QSerialPort* m_serialPort = nullptr;
    bool m_connected = false;
};

} // namespace NiceTerm

#endif // NICETERM_SERIALBACKEND_H
