#include <QtTest>
#include "../src/backend/SerialBackend.h"
#include "../src/backend/LocalBackend.h"
#include "../src/core/SessionConfig.h"
#include "Version.h"

using namespace NiceTerm;

class TestSerial : public QObject {
    Q_OBJECT

private slots:
    void testVersionMacros();
    void testSessionConfigSerialSerialization();
    void testSessionConfigSerialDefaults();
    void testSerialBackendParsers();
    void testAvailablePorts();
    void testSerialBackendErrorOnInvalidPort();
    void testSerialBackendInitialState();
    void testSessionConfigLocalSerialization();
    void testLocalBackendShellDiscovery();
    void testLocalBackendInitialState();
};

void TestSerial::testVersionMacros() {
    QCOMPARE(NICETERM_VERSION_MAJOR, 1);
    QCOMPARE(NICETERM_VERSION_MINOR, 1);
    QCOMPARE(NICETERM_VERSION_PATCH, 0);
    QCOMPARE(QString(NICETERM_VERSION_STRING), QString("1.1.0"));
    QVERIFY(!QString(NICETERM_GIT_HASH).isEmpty());
    QVERIFY(QString(NICETERM_FULL_VERSION_STRING).startsWith("1.1.0"));
}

void TestSerial::testSessionConfigSerialSerialization() {
    SessionConfig cfg;
    cfg.name = "ESP32 Serial Console";
    cfg.protocol = "Serial";
    cfg.portName = "COM4";
    cfg.baudRate = 921600;
    cfg.dataBits = 8;
    cfg.parity = "Even";
    cfg.stopBits = "1.5";
    cfg.flowControl = "Hardware";
    cfg.localEcho = true;
    cfg.newlineTx = "CR";
    cfg.newlineRx = "CRLF";
    cfg.dtrOnOpen = false;
    cfg.rtsOnOpen = false;

    QJsonObject json = cfg.toJson(false);
    SessionConfig parsed = SessionConfig::fromJson(json);

    QCOMPARE(parsed.name, QString("ESP32 Serial Console"));
    QCOMPARE(parsed.protocol, QString("Serial"));
    QCOMPARE(parsed.portName, QString("COM4"));
    QCOMPARE(parsed.baudRate, 921600);
    QCOMPARE(parsed.dataBits, 8);
    QCOMPARE(parsed.parity, QString("Even"));
    QCOMPARE(parsed.stopBits, QString("1.5"));
    QCOMPARE(parsed.flowControl, QString("Hardware"));
    QCOMPARE(parsed.localEcho, true);
    QCOMPARE(parsed.newlineTx, QString("CR"));
    QCOMPARE(parsed.newlineRx, QString("CRLF"));
    QCOMPARE(parsed.dtrOnOpen, false);
    QCOMPARE(parsed.rtsOnOpen, false);
}

void TestSerial::testSessionConfigSerialDefaults() {
    SessionConfig cfg;
    QCOMPARE(cfg.baudRate, 115200);
    QCOMPARE(cfg.dataBits, 8);
    QCOMPARE(cfg.parity, QString("None"));
    QCOMPARE(cfg.stopBits, QString("1"));
    QCOMPARE(cfg.flowControl, QString("None"));
    QCOMPARE(cfg.localEcho, false);
    QCOMPARE(cfg.newlineTx, QString("CRLF"));
    QCOMPARE(cfg.newlineRx, QString("LF"));
    QCOMPARE(cfg.dtrOnOpen, true);
    QCOMPARE(cfg.rtsOnOpen, true);
}

void TestSerial::testSerialBackendParsers() {
    // Baud rate
    QCOMPARE(SerialBackend::parseBaudRate(9600), QSerialPort::Baud9600);
    QCOMPARE(SerialBackend::parseBaudRate(115200), QSerialPort::Baud115200);
    QCOMPARE(static_cast<int>(SerialBackend::parseBaudRate(74880)), 74880);

    // Data bits
    QCOMPARE(SerialBackend::parseDataBits(5), QSerialPort::Data5);
    QCOMPARE(SerialBackend::parseDataBits(6), QSerialPort::Data6);
    QCOMPARE(SerialBackend::parseDataBits(7), QSerialPort::Data7);
    QCOMPARE(SerialBackend::parseDataBits(8), QSerialPort::Data8);

    // Parity
    QCOMPARE(SerialBackend::parseParity("None"), QSerialPort::NoParity);
    QCOMPARE(SerialBackend::parseParity("Even"), QSerialPort::EvenParity);
    QCOMPARE(SerialBackend::parseParity("Odd"), QSerialPort::OddParity);
    QCOMPARE(SerialBackend::parseParity("Mark"), QSerialPort::MarkParity);
    QCOMPARE(SerialBackend::parseParity("Space"), QSerialPort::SpaceParity);

    // Stop bits
    QCOMPARE(SerialBackend::parseStopBits("1"), QSerialPort::OneStop);
    QCOMPARE(SerialBackend::parseStopBits("1.5"), QSerialPort::OneAndHalfStop);
    QCOMPARE(SerialBackend::parseStopBits("2"), QSerialPort::TwoStop);

    // Flow control
    QCOMPARE(SerialBackend::parseFlowControl("None"), QSerialPort::NoFlowControl);
    QCOMPARE(SerialBackend::parseFlowControl("Hardware (RTS/CTS)"), QSerialPort::HardwareControl);
    QCOMPARE(SerialBackend::parseFlowControl("Software (XON/XOFF)"), QSerialPort::SoftwareControl);
}

void TestSerial::testAvailablePorts() {
    auto ports = SerialBackend::availablePorts();
    // Simply verify that calling availablePorts does not crash or throw
    QVERIFY(ports.size() >= 0);
}

void TestSerial::testSerialBackendInitialState() {
    SerialBackend backend;
    QVERIFY(!backend.isConnected());
    QCOMPARE(backend.statusString(), QString("Disconnected"));
    QVERIFY(!backend.isDtr());
    QVERIFY(!backend.isRts());
}

void TestSerial::testSerialBackendErrorOnInvalidPort() {
    SerialBackend backend;
    SessionConfig cfg;
    cfg.protocol = "Serial";
    cfg.portName = "/dev/non_existent_serial_port_99999_xyz";

    bool gotError = false;
    bool gotDisconnect = false;
    QString errorMsg;

    connect(&backend, &ITerminalBackend::errorOccurred, this, [&](const QString& err) {
        gotError = true;
        errorMsg = err;
    });

    connect(&backend, &ITerminalBackend::disconnected, this, [&](const QString&) {
        gotDisconnect = true;
    });

    backend.connectSession(cfg);

    QVERIFY(gotError);
    QVERIFY(gotDisconnect);
    QVERIFY(!backend.isConnected());
    QVERIFY(errorMsg.contains("/dev/non_existent_serial_port_99999_xyz"));
}

void TestSerial::testSessionConfigLocalSerialization() {
    SessionConfig cfg;
    cfg.name = "My Bash Shell";
    cfg.protocol = "Local";
    cfg.localShell = "/bin/bash";
    cfg.localShellArgs = "-l";
    cfg.workingDirectory = "/var/log";

    QJsonObject json = cfg.toJson(false);
    SessionConfig parsed = SessionConfig::fromJson(json);

    QCOMPARE(parsed.name, QString("My Bash Shell"));
    QCOMPARE(parsed.protocol, QString("Local"));
    QCOMPARE(parsed.localShell, QString("/bin/bash"));
    QCOMPARE(parsed.localShellArgs, QString("-l"));
    QCOMPARE(parsed.workingDirectory, QString("/var/log"));
}

void TestSerial::testLocalBackendShellDiscovery() {
    QString defShell = LocalBackend::defaultShell();
    QVERIFY(!defShell.isEmpty());

    auto shells = LocalBackend::availableShells();
    QVERIFY(!shells.isEmpty());
    QVERIFY(shells.contains(defShell));
}

void TestSerial::testLocalBackendInitialState() {
    LocalBackend backend;
    QVERIFY(!backend.isConnected());
    QCOMPARE(backend.statusString(), QString("Disconnected"));
}

QTEST_MAIN(TestSerial)
#include "test_serial.moc"

