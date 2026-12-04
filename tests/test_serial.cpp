#include <QtTest>
#include "../src/backend/SerialBackend.h"
#include "../src/backend/SerialDeviceResolver.h"
#include "../src/backend/LocalBackend.h"
#include "../src/core/SessionConfig.h"
#include "../src/core/ConfigManager.h"
#include "../src/ui/SessionDialog.h"
#include "Version.h"

using namespace NiceTerm;

class TestSerial : public QObject {
    Q_OBJECT

private slots:
    void testVersionMacros();
    void testSessionConfigSerialSerialization();
    void testSessionConfigSerialDefaults();
    void testSessionConfigDeviceIdentificationSerialization();
    void testSerialDeviceResolverFixedPort();
    void testSerialDeviceResolverMissingDeviceDiagnostic();
    void testSerialDeviceResolverFormatters();
    void testSerialDeviceResolverStrictMatching();
    void testSerialUsbPathResolution();
    void testUsbLocationRegexBoundaries();
    void testConfigManagerUpdateSessionPort();
    void testGenericSerialNumberDetection();
    void testSerialBackendParsers();
    void testAvailablePorts();
    void testSerialBackendErrorOnInvalidPort();
    void testSerialBackendInitialState();
    void testSessionConfigLocalSerialization();
    void testLocalBackendShellDiscovery();
    void testLocalBackendInitialState();
    void testSessionDialogPreservesDisconnectedSerialInfo();
    void testSessionDialogPreservesDisconnectedWithEmptyPortName();
    void testSessionDialogCustomPortEntry();
    void testSessionDialogSelectedPortPreservesHardware();
};

void TestSerial::testVersionMacros() {
    QVERIFY(NICETERM_VERSION_MAJOR >= 1);
    QVERIFY(NICETERM_VERSION_MINOR >= 0);
    QVERIFY(NICETERM_VERSION_PATCH >= 0);
    QString expected = QString("%1.%2.%3")
        .arg(NICETERM_VERSION_MAJOR)
        .arg(NICETERM_VERSION_MINOR)
        .arg(NICETERM_VERSION_PATCH);
    QCOMPARE(QString(NICETERM_VERSION_STRING), expected);
    QVERIFY(!QString(NICETERM_GIT_HASH).isEmpty());
    QVERIFY(QString(NICETERM_FULL_VERSION_STRING).startsWith(expected));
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
    QCOMPARE(cfg.serialDeviceMatchMode, QString("HardwareId"));
    QCOMPARE(cfg.serialRequireExactMatch, true);
    QCOMPARE(cfg.serialSerialNumber, QString(""));
    QCOMPARE(cfg.serialVendorId, 0);
    QCOMPARE(cfg.serialProductId, 0);
}

void TestSerial::testSessionConfigDeviceIdentificationSerialization() {
    SessionConfig cfg;
    cfg.name = "FTDI UART Adapter";
    cfg.protocol = "Serial";
    cfg.portName = "ttyUSB0";
    cfg.serialDeviceMatchMode = "UsbPath";
    cfg.serialRequireExactMatch = true;
    cfg.serialUsbPath = "pci-0000:00:14.0-usb-0:11.1.1:1.0-port0";
    cfg.serialSerialNumber = "A50285BI";
    cfg.serialVendorId = 0x0403;
    cfg.serialProductId = 0x6001;
    cfg.serialDescription = "FT232R USB UART";
    cfg.serialManufacturer = "FTDI";

    QJsonObject json = cfg.toJson(false);
    SessionConfig parsed = SessionConfig::fromJson(json);

    QCOMPARE(parsed.serialDeviceMatchMode, QString("UsbPath"));
    QCOMPARE(parsed.serialRequireExactMatch, true);
    QCOMPARE(parsed.serialUsbPath, QString("pci-0000:00:14.0-usb-0:11.1.1:1.0-port0"));
    QCOMPARE(parsed.serialSerialNumber, QString("A50285BI"));
    QCOMPARE(parsed.serialVendorId, 0x0403);
    QCOMPARE(parsed.serialProductId, 0x6001);
    QCOMPARE(parsed.serialDescription, QString("FT232R USB UART"));
    QCOMPARE(parsed.serialManufacturer, QString("FTDI"));
}

void TestSerial::testSerialDeviceResolverFixedPort() {
    SessionConfig cfg;
    cfg.serialDeviceMatchMode = "FixedPort";
    cfg.portName = "COM99";

    // Pass empty port list
    QList<QSerialPortInfo> ports;
    SerialResolutionResult res = SerialDeviceResolver::resolvePort(cfg, ports);

    QCOMPARE(res.resolvedPortName, QString("COM99"));
    QCOMPARE(res.reason, SerialMatchReason::FixedPort);
    QVERIFY(!res.success); // COM99 was not in the ports list
}

void TestSerial::testSerialDeviceResolverMissingDeviceDiagnostic() {
    SessionConfig cfg;
    cfg.serialDeviceMatchMode = "HardwareId";
    cfg.serialSerialNumber = "NON_EXISTENT_SN_12345";
    cfg.serialVendorId = 0x1234;
    cfg.serialProductId = 0x5678;
    cfg.serialDescription = "Widget Pro";
    cfg.portName = "COM3";

    QList<QSerialPortInfo> ports;
    SerialResolutionResult res = SerialDeviceResolver::resolvePort(cfg, ports);

    QVERIFY(!res.success);
    QCOMPARE(res.reason, SerialMatchReason::NotFound);
    QVERIFY(res.diagnosticMessage.contains("Widget Pro"));
    QVERIFY(res.diagnosticMessage.contains("NON_EXISTENT_SN_12345"));
}

void TestSerial::testSerialDeviceResolverFormatters() {
    SessionConfig cfg;
    cfg.serialDescription = "CP2102 USB Bridge";
    cfg.serialSerialNumber = "0001";
    cfg.serialVendorId = 0x10C4;
    cfg.serialProductId = 0xEA60;

    QString summary = SerialDeviceResolver::formatHardwareSummary(cfg);
    QVERIFY(summary.contains("CP2102 USB Bridge"));
    QVERIFY(summary.contains("S/N: 0001"));
}

void TestSerial::testSerialDeviceResolverStrictMatching() {
    QList<QSerialPortInfo> ports; // Empty ports list simulates all devices unplugged

    // Test 1: FixedPort with serialRequireExactMatch = true
    {
        SessionConfig cfg;
        cfg.serialDeviceMatchMode = "FixedPort";
        cfg.serialRequireExactMatch = true;
        cfg.portName = "ttyUSB99";
        cfg.serialVendorId = 0x10C4;
        cfg.serialProductId = 0xEA60;

        SerialResolutionResult res = SerialDeviceResolver::resolvePort(cfg, ports);
        QVERIFY(!res.success);
        QCOMPARE(res.reason, SerialMatchReason::FixedPort);
        QVERIFY(res.diagnosticMessage.contains("Connection restricted"));
    }

    // Test 2: UsbPath with serialRequireExactMatch = true
    {
        SessionConfig cfg;
        cfg.serialDeviceMatchMode = "UsbPath";
        cfg.serialRequireExactMatch = true;
        cfg.serialUsbPath = "pci-0000:00:14.0-usb-0:99.99:1.0-port0";
        cfg.portName = "ttyUSB0";

        SerialResolutionResult res = SerialDeviceResolver::resolvePort(cfg, ports);
        QVERIFY(!res.success);
        QCOMPARE(res.reason, SerialMatchReason::MismatchRestricted);
        QVERIFY(res.diagnosticMessage.contains("Connection restricted"));
    }

    // Test 3: HardwareId with serialRequireExactMatch = true
    {
        SessionConfig cfg;
        cfg.serialDeviceMatchMode = "HardwareId";
        cfg.serialRequireExactMatch = true;
        cfg.serialSerialNumber = "UNIQUE_SN_ABC123";
        cfg.serialVendorId = 0x0403;
        cfg.serialProductId = 0x6001;
        cfg.portName = "ttyUSB0";

        SerialResolutionResult res = SerialDeviceResolver::resolvePort(cfg, ports);
        QVERIFY(!res.success);
        QCOMPARE(res.reason, SerialMatchReason::NotFound);
        QVERIFY(res.diagnosticMessage.contains("Connection restricted"));
        QVERIFY(res.diagnosticMessage.contains("UNIQUE_SN_ABC123"));
    }
}

void TestSerial::testSerialUsbPathResolution() {
    QString loc1 = SerialDeviceResolver::cleanUsbLocation("pci-0000:00:14.0-usb-0:11.1.1:1.0-port0");
    QCOMPARE(loc1, QString("11.1.1"));

    QString loc2 = SerialDeviceResolver::cleanUsbLocation("pci-0000:00:14.0-usbv2-0:11.2:1.0-port0");
    QCOMPARE(loc2, QString("11.2"));

    QString loc3 = SerialDeviceResolver::cleanUsbLocation("1-11.1.1:1.0");
    QCOMPARE(loc3, QString("1-11.1.1"));

    QString loc4 = SerialDeviceResolver::cleanUsbLocation("pci-0000:00:14.0-usb-0:4:1.0-port0");
    QCOMPARE(loc4, QString("4"));
}

void TestSerial::testUsbLocationRegexBoundaries() {
    // Port 4 must match USB path containing /1-4: or /1-4/ but NOT Intel controller 0000:00:14.0 or /1-14:
    QString cleanLoc = "4";
    QRegularExpression sysRegex(QString("/[0-9]+-%1[:/]").arg(QRegularExpression::escape(cleanLoc)));

    QString intelPciUsb13 = "/sys/devices/pci0000:00/0000:00:14.0/usb1/1-13/1-13.1/1-13.1.1/1-13.1.1:1.0/ttyUSB0";
    QVERIFY(!sysRegex.match(intelPciUsb13).hasMatch());

    QString intelPciUsb14 = "/sys/devices/pci0000:00/0000:00:14.0/usb1/1-14/1-14:1.0/ttyUSB0";
    QVERIFY(!sysRegex.match(intelPciUsb14).hasMatch());

    QString intelPciUsb4 = "/sys/devices/pci0000:00/0000:00:14.0/usb1/1-4/1-4:1.0/ttyUSB1";
    QVERIFY(sysRegex.match(intelPciUsb4).hasMatch());

    // Sysfs with hub hierarchy e.g. 1-11.1.1
    QString hubLoc = "11.1.1";
    QRegularExpression hubRegex(QString("/[0-9]+-%1[:/]").arg(QRegularExpression::escape(hubLoc)));
    QString intelHubPath = "/sys/devices/pci0000:00/0000:00:14.0/usb1/1-11/1-11.1/1-11.1.1/1-11.1.1:1.0/ttyUSB2";
    QVERIFY(hubRegex.match(intelHubPath).hasMatch());

    QString intelHubPathMismatch = "/sys/devices/pci0000:00/0000:00:14.0/usb1/1-11/1-11.1/1-11.1.10/1-11.1.10:1.0/ttyUSB3";
    QVERIFY(!hubRegex.match(intelHubPathMismatch).hasMatch());
}

void TestSerial::testConfigManagerUpdateSessionPort() {
    SessionConfig cfg;
    cfg.id = "test-serial-update-port-id";
    cfg.name = "My Serial Session";
    cfg.protocol = "Serial";
    cfg.portName = "ttyUSB0";
    cfg.serialDeviceMatchMode = "UsbPath";
    cfg.serialUsbPath = "pci-0000:00:14.0-usb-0:4:1.0-port0";

    ConfigManager::instance().addOrUpdateSession(cfg);

    // Update port to ttyUSB1 dynamically (as on reboot)
    bool ok = ConfigManager::instance().updateSessionPort(cfg.id, "ttyUSB1");
    QVERIFY(ok);

    SessionConfig loaded = ConfigManager::instance().getSession(cfg.id);
    QCOMPARE(loaded.portName, QString("ttyUSB1"));

    // Updating to same port should return false (no-op)
    bool noOp = ConfigManager::instance().updateSessionPort(cfg.id, "ttyUSB1");
    QVERIFY(!noOp);

    // Clean up
    ConfigManager::instance().removeSession(cfg.id);
}

void TestSerial::testGenericSerialNumberDetection() {
    QVERIFY(SerialDeviceResolver::isGenericSerialNumber("0001"));
    QVERIFY(SerialDeviceResolver::isGenericSerialNumber("123456"));
    QVERIFY(SerialDeviceResolver::isGenericSerialNumber("0"));
    QVERIFY(SerialDeviceResolver::isGenericSerialNumber(""));

    QVERIFY(!SerialDeviceResolver::isGenericSerialNumber("A50285BI"));
    QVERIFY(!SerialDeviceResolver::isGenericSerialNumber("E6614103E7233E35"));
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

void TestSerial::testSessionDialogPreservesDisconnectedSerialInfo() {
    SessionConfig cfg;
    cfg.id = "nodemcu-uuid-999";
    cfg.name = "nodemcu";
    cfg.folder = "homenode";
    cfg.protocol = "Serial";
    cfg.portName = "ttyUSB99"; // Non-existent/disconnected port
    cfg.serialDeviceMatchMode = "UsbPath";
    cfg.serialRequireExactMatch = true;
    cfg.serialUsbPath = "pci-0000:00:14.0-usb-0:4:1.0-port0";
    cfg.serialSerialNumber = "0001";
    cfg.serialVendorId = 0x10C4;
    cfg.serialProductId = 0xEA60;
    cfg.serialDescription = "NodeMCU CP2102 UART";
    cfg.serialManufacturer = "Silicon Labs";
    cfg.baudRate = 115200;

    // Instantiate SessionDialog with this disconnected serial config
    SessionDialog dlg(cfg);

    // Reading sessionConfig() immediately (simulating pressing OK without changing anything)
    SessionConfig saved = dlg.sessionConfig();

    // Verify all hardware identification and port settings are preserved!
    QCOMPARE(saved.name, QString("nodemcu"));
    QCOMPARE(saved.folder, QString("homenode"));
    QCOMPARE(saved.protocol, QString("Serial"));
    QCOMPARE(saved.portName, QString("ttyUSB99"));
    QCOMPARE(saved.serialDeviceMatchMode, QString("UsbPath"));
    QCOMPARE(saved.serialRequireExactMatch, true);
    QCOMPARE(saved.serialUsbPath, QString("pci-0000:00:14.0-usb-0:4:1.0-port0"));
    QCOMPARE(saved.serialSerialNumber, QString("0001"));
    QCOMPARE(saved.serialVendorId, 0x10C4);
    QCOMPARE(saved.serialProductId, 0xEA60);
    QCOMPARE(saved.serialDescription, QString("NodeMCU CP2102 UART"));
    QCOMPARE(saved.serialManufacturer, QString("Silicon Labs"));
    QCOMPARE(saved.baudRate, 115200);
}

void TestSerial::testSessionDialogPreservesDisconnectedWithEmptyPortName() {
    SessionConfig cfg;
    cfg.id = "nodemcu-empty-port";
    cfg.name = "nodemcu";
    cfg.protocol = "Serial";
    cfg.portName = ""; // Empty port name (pure dynamic USB matching)
    cfg.serialDeviceMatchMode = "UsbPath";
    cfg.serialRequireExactMatch = true;
    cfg.serialUsbPath = "pci-0000:00:14.0-usb-0:4:1.0-port0";
    cfg.serialSerialNumber = "NODEMCU_BETA_01";
    cfg.serialVendorId = 0x10C4;
    cfg.serialProductId = 0xEA60;
    cfg.serialDescription = "Nodemcu Beta Gateway";
    cfg.serialManufacturer = "Silicon Labs";

    SessionDialog dlg(cfg);
    SessionConfig saved = dlg.sessionConfig();

    QCOMPARE(saved.portName, QString("")); // Must remain empty, NOT formatted label
    QCOMPARE(saved.serialDeviceMatchMode, QString("UsbPath"));
    QCOMPARE(saved.serialRequireExactMatch, true);
    QCOMPARE(saved.serialUsbPath, QString("pci-0000:00:14.0-usb-0:4:1.0-port0"));
    QCOMPARE(saved.serialSerialNumber, QString("NODEMCU_BETA_01"));
    QCOMPARE(saved.serialVendorId, 0x10C4);
    QCOMPARE(saved.serialProductId, 0xEA60);
    QCOMPARE(saved.serialDescription, QString("Nodemcu Beta Gateway"));
    QCOMPARE(saved.serialManufacturer, QString("Silicon Labs"));
}

void TestSerial::testSessionDialogCustomPortEntry() {
    SessionConfig cfg;
    cfg.name = "custom_serial";
    cfg.protocol = "Serial";

    SessionDialog dlg(cfg);
    // Find combo and enter custom port name
    auto combo = dlg.findChild<QComboBox*>("serialPortCombo");
    QVERIFY(combo != nullptr);
    combo->setEditText("/dev/ttyCustomUSB42");

    SessionConfig saved = dlg.sessionConfig();
    QCOMPARE(saved.portName, QString("/dev/ttyCustomUSB42"));
    QCOMPARE(saved.serialDeviceMatchMode, QString("FixedPort"));
    QCOMPARE(saved.serialUsbPath, QString(""));
    QCOMPARE(saved.serialSerialNumber, QString(""));
    QCOMPARE(saved.serialVendorId, 0);
    QCOMPARE(saved.serialProductId, 0);
}

void TestSerial::testSessionDialogSelectedPortPreservesHardware() {
    SessionConfig cfg;
    cfg.name = "new_serial";
    cfg.protocol = "Serial";

    SessionDialog dlg(cfg);
    auto combo = dlg.findChild<QComboBox*>("serialPortCombo");
    QVERIFY(combo != nullptr);

    // If available ports exist in the environment (e.g. ttyS0), verify selecting it preserves detected attributes
    if (combo->count() > 0) {
        combo->setCurrentIndex(0);
        SessionConfig saved = dlg.sessionConfig();
        QCOMPARE(saved.portName, combo->itemData(0).toString());
        // Verify hardware details are kept as detected and not cleared
        QCOMPARE(saved.serialVendorId, combo->itemData(0, Qt::UserRole + 2).toInt());
        QCOMPARE(saved.serialProductId, combo->itemData(0, Qt::UserRole + 3).toInt());
    }
}

QTEST_MAIN(TestSerial)
#include "test_serial.moc"

