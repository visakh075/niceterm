#include "SerialBackend.h"
#include "SerialDeviceResolver.h"
#include "../core/ConfigManager.h"
#include <QDebug>

namespace NiceTerm {

SerialBackend::SerialBackend(QObject* parent) : ITerminalBackend(parent) {}

SerialBackend::~SerialBackend() {
    disconnectSession();
}

void SerialBackend::connectSession(const SessionConfig& config) {
    m_config = config;

    if (m_serialPort) {
        m_serialPort->close();
        m_serialPort->deleteLater();
        m_serialPort = nullptr;
    }

    // Resolve port using SerialDeviceResolver
    SerialResolutionResult res = SerialDeviceResolver::resolvePort(m_config);
    if (!res.success) {
        QString err = res.diagnosticMessage.isEmpty()
            ? QString("Target serial device was not found.")
            : res.diagnosticMessage;
        QString banner = QString("\r\n\033[1;31m[%1]\033[0m\r\n\r\n").arg(err);
        emit dataReceived(banner.toUtf8());
        emit errorOccurred(err);
        emit disconnected(err);
        return;
    }

    m_serialPort = new QSerialPort(this);

    QString port = res.resolvedPortName.trimmed();
    if (port.isEmpty()) {
#ifdef Q_OS_WIN
        port = "COM1";
#else
        port = "/dev/ttyUSB0";
#endif
    }
    m_config.portName = port; // Update active port
    m_serialPort->setPortName(port);

    // Persist updated port to session config across reboots if changed
    if (!m_config.id.isEmpty()) {
        ConfigManager::instance().updateSessionPort(m_config.id, port);
    }

    // Apply baud rate (handles both standard enum and custom integer baud rates)
    m_serialPort->setBaudRate(m_config.baudRate > 0 ? m_config.baudRate : 115200);

    // Apply framing parameters
    m_serialPort->setDataBits(parseDataBits(m_config.dataBits));
    m_serialPort->setParity(parseParity(m_config.parity));
    m_serialPort->setStopBits(parseStopBits(m_config.stopBits));
    m_serialPort->setFlowControl(parseFlowControl(m_config.flowControl));

    if (!m_serialPort->open(QIODevice::ReadWrite)) {
        QString errStr = m_serialPort->errorString();
        qWarning().noquote() << QString("[SerialBackend] Failed to open %1: %2").arg(port, errStr);
        emit errorOccurred(QString("Failed to open serial port %1: %2").arg(port, errStr));
        emit disconnected(QString("Port %1 open failed: %2").arg(port, errStr));
        return;
    }

    connect(m_serialPort, &QSerialPort::readyRead, this, &SerialBackend::onReadyRead);
    connect(m_serialPort, &QSerialPort::errorOccurred, this, &SerialBackend::onErrorOccurred);

    // Apply initial line states
    m_serialPort->setDataTerminalReady(m_config.dtrOnOpen);
    m_serialPort->setRequestToSend(m_config.rtsOnOpen);

    m_connected = true;

    QString parityChar = "N";
    if (m_config.parity.startsWith("E", Qt::CaseInsensitive)) parityChar = "E";
    else if (m_config.parity.startsWith("O", Qt::CaseInsensitive)) parityChar = "O";
    else if (m_config.parity.startsWith("M", Qt::CaseInsensitive)) parityChar = "M";
    else if (m_config.parity.startsWith("S", Qt::CaseInsensitive)) parityChar = "S";

    QString resolvedNote;
    if (res.reason == SerialMatchReason::UsbPhysicalPath) {
        QString loc = SerialDeviceResolver::cleanUsbLocation(m_config.serialUsbPath);
        resolvedNote = QString(" (matched USB Port %1)").arg(loc.isEmpty() ? m_config.serialUsbPath : loc);
    } else if (res.reason == SerialMatchReason::ExactSerialNumber && !m_config.serialSerialNumber.isEmpty()) {
        resolvedNote = QString(" (matched device S/N: %1)").arg(m_config.serialSerialNumber);
    } else if ((res.reason == SerialMatchReason::VidPidAndDescription || res.reason == SerialMatchReason::VidPidOnly) && !res.deviceTitle.isEmpty()) {
        resolvedNote = QString(" (matched device: %1)").arg(res.deviceTitle);
    }

    QString connMsg = QString("\r\n[Connected to %1%2 — %3 baud, %4%5%6]\r\n\r\n")
        .arg(port, resolvedNote)
        .arg(m_config.baudRate > 0 ? m_config.baudRate : 115200)
        .arg(m_config.dataBits)
        .arg(parityChar)
        .arg(m_config.stopBits.startsWith("2") ? "2" : m_config.stopBits.startsWith("1.5") ? "1.5" : "1");

    qInfo().noquote() << QString("[SerialBackend] Connected '%1' on %2 (%3 baud)").arg(m_config.name, port).arg(m_config.baudRate > 0 ? m_config.baudRate : 115200);
    emit dataReceived(connMsg.toUtf8());
    emit connected();
}

void SerialBackend::disconnectSession() {
    if (m_serialPort) {
        if (m_serialPort->isOpen()) {
            m_serialPort->close();
        }
        m_serialPort->deleteLater();
        m_serialPort = nullptr;
    }

    if (m_connected) {
        m_connected = false;
        qInfo().noquote() << QString("[SerialBackend] Closed '%1' (%2)").arg(m_config.name, m_config.portName);
        emit disconnected("Serial port closed.");
    }
}

void SerialBackend::writeData(const QByteArray& data) {
    if (!m_connected || !m_serialPort || !m_serialPort->isOpen()) {
        return;
    }

    QByteArray txData = data;

    // Enter key translation according to newlineTx setting
    if (m_config.newlineTx == "CRLF") {
        if (txData == "\r") {
            txData = "\r\n";
        }
    } else if (m_config.newlineTx == "LF") {
        if (txData == "\r") {
            txData = "\n";
        }
    }

    // Half-duplex local echo
    if (m_config.localEcho) {
        emit dataReceived(txData);
    }

    m_serialPort->write(txData);
}

void SerialBackend::resizePty(int rows, int cols) {
    Q_UNUSED(rows);
    Q_UNUSED(cols);
    // Serial hardware ports do not have software terminal window dimensions
}

bool SerialBackend::isConnected() const {
    return m_connected && m_serialPort && m_serialPort->isOpen();
}

QString SerialBackend::statusString() const {
    if (!isConnected()) {
        return "Disconnected";
    }
    QString title = !m_config.serialDescription.isEmpty()
        ? m_config.serialDescription
        : m_config.portName;
    return QString("%1 (%2) — %3 baud").arg(title, m_config.portName).arg(m_config.baudRate);
}

void SerialBackend::sendBreak(int durationMs) {
    if (!m_serialPort || !m_serialPort->isOpen()) return;

    m_serialPort->setBreakEnabled(true);
    QTimer::singleShot(durationMs, this, [this]() {
        if (m_serialPort && m_serialPort->isOpen()) {
            m_serialPort->setBreakEnabled(false);
        }
    });
}

void SerialBackend::setDtr(bool set) {
    if (m_serialPort && m_serialPort->isOpen()) {
        m_serialPort->setDataTerminalReady(set);
    }
}

void SerialBackend::setRts(bool set) {
    if (m_serialPort && m_serialPort->isOpen()) {
        m_serialPort->setRequestToSend(set);
    }
}

bool SerialBackend::isDtr() const {
    return (m_serialPort && m_serialPort->isOpen()) ? m_serialPort->isDataTerminalReady() : false;
}

bool SerialBackend::isRts() const {
    return (m_serialPort && m_serialPort->isOpen()) ? m_serialPort->isRequestToSend() : false;
}

QSerialPort::PinoutSignals SerialBackend::pinoutSignals() const {
    if (m_serialPort && m_serialPort->isOpen()) {
        return m_serialPort->pinoutSignals();
    }
    return QSerialPort::NoSignal;
}

void SerialBackend::onReadyRead() {
    if (!m_serialPort) return;
    QByteArray data = m_serialPort->readAll();
    if (!data.isEmpty()) {
        emit dataReceived(data);
    }
}

void SerialBackend::onErrorOccurred(QSerialPort::SerialPortError error) {
    if (error == QSerialPort::NoError) return;
    if (!m_connected) return;

    if (error == QSerialPort::ResourceError || error == QSerialPort::DeviceNotFoundError) {
        QString errStr = m_serialPort ? m_serialPort->errorString() : "Device error";
        emit errorOccurred(QString("Serial connection lost: %1").arg(errStr));
        disconnectSession();
    } else {
        if (m_serialPort) {
            emit errorOccurred(m_serialPort->errorString());
        }
    }
}

QList<QSerialPortInfo> SerialBackend::availablePorts() {
    return QSerialPortInfo::availablePorts();
}

QSerialPort::BaudRate SerialBackend::parseBaudRate(int baud) {
    switch (baud) {
    case 1200:   return QSerialPort::Baud1200;
    case 2400:   return QSerialPort::Baud2400;
    case 4800:   return QSerialPort::Baud4800;
    case 9600:   return QSerialPort::Baud9600;
    case 19200:  return QSerialPort::Baud19200;
    case 38400:  return QSerialPort::Baud38400;
    case 57600:  return QSerialPort::Baud57600;
    case 115200: return QSerialPort::Baud115200;
    default:     return static_cast<QSerialPort::BaudRate>(baud);
    }
}

QSerialPort::DataBits SerialBackend::parseDataBits(int bits) {
    switch (bits) {
    case 5: return QSerialPort::Data5;
    case 6: return QSerialPort::Data6;
    case 7: return QSerialPort::Data7;
    case 8:
    default: return QSerialPort::Data8;
    }
}

QSerialPort::Parity SerialBackend::parseParity(const QString& parity) {
    QString p = parity.trimmed().toLower();
    if (p.startsWith('e')) return QSerialPort::EvenParity;
    if (p.startsWith('o')) return QSerialPort::OddParity;
    if (p.startsWith('m')) return QSerialPort::MarkParity;
    if (p.startsWith('s')) return QSerialPort::SpaceParity;
    return QSerialPort::NoParity;
}

QSerialPort::StopBits SerialBackend::parseStopBits(const QString& stopBits) {
    QString s = stopBits.trimmed();
    if (s.startsWith("1.5")) return QSerialPort::OneAndHalfStop;
    if (s.startsWith('2')) return QSerialPort::TwoStop;
    return QSerialPort::OneStop;
}

QSerialPort::FlowControl SerialBackend::parseFlowControl(const QString& flowControl) {
    QString f = flowControl.trimmed().toLower();
    if (f.startsWith('h') || f.contains("rts")) return QSerialPort::HardwareControl;
    if (f.startsWith('s') || f.contains("xon")) return QSerialPort::SoftwareControl;
    return QSerialPort::NoFlowControl;
}

} // namespace NiceTerm
