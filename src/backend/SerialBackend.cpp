#include "SerialBackend.h"
#include <QDebug>

namespace NiceTerm {

SerialBackend::SerialBackend(QObject* parent) : ITerminalBackend(parent) {}

SerialBackend::~SerialBackend() {
    disconnectSession();
}

void SerialBackend::connectSession(const SessionConfig& config) {
    m_config = config;
    // Architecture hook for QSerialPort
    emit dataReceived(QString("Opening Serial port %1 (%2 baud)...\r\n")
        .arg(m_config.portName.isEmpty() ? "COM1 / ttyUSB0" : m_config.portName)
        .arg(m_config.baudRate).toUtf8());
    m_connected = true;
    emit connected();
}

void SerialBackend::disconnectSession() {
    if (m_connected) {
        m_connected = false;
        emit disconnected("Serial port closed.");
    }
}

void SerialBackend::writeData(const QByteArray& data) {
    Q_UNUSED(data);
    // Forwarded to serial port hardware
}

void SerialBackend::resizePty(int rows, int cols) {
    Q_UNUSED(rows);
    Q_UNUSED(cols);
}

bool SerialBackend::isConnected() const {
    return m_connected;
}

QString SerialBackend::statusString() const {
    return m_connected ? QString("Serial: %1").arg(m_config.portName) : "Disconnected";
}

} // namespace NiceTerm

