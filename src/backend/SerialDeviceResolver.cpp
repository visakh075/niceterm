#include "SerialDeviceResolver.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace NiceTerm {

bool SerialDeviceResolver::isGenericSerialNumber(const QString& serialNumber) {
    QString sn = serialNumber.trimmed();
    if (sn.isEmpty()) return true;
    if (sn == "0001" || sn == "0" || sn == "1" || sn == "123456" ||
        sn == "12345678" || sn == "00000000" || sn == "DEMO" || sn == "TEST") {
        return true;
    }
    return false;
}

QString SerialDeviceResolver::getUsbPathForPort(const QString& portName) {
    if (portName.isEmpty()) return QString();

#ifdef Q_OS_LINUX
    // 1. Check /dev/serial/by-path/ symlinks
    QDir byPathDir("/dev/serial/by-path");
    if (byPathDir.exists()) {
        const QFileInfoList entries = byPathDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo& fi : entries) {
            QString target = fi.symLinkTarget();
            if (target.endsWith("/" + portName) || target == portName) {
                return fi.fileName(); // e.g. "pci-0000:00:14.0-usb-0:11.1.1:1.0-port0"
            }
        }
    }

    // 2. Fallback to /sys/class/tty/<portName>/device
    QString sysPath = QString("/sys/class/tty/%1/device").arg(portName);
    QFileInfo sysFi(sysPath);
    if (sysFi.exists()) {
        QString canon = sysFi.canonicalFilePath();
        QStringList parts = canon.split('/', Qt::SkipEmptyParts);
        for (int i = parts.size() - 1; i >= 0; --i) {
            if (parts[i].contains(':') && parts[i].contains('-')) {
                return parts[i]; // e.g. "1-11.1.1:1.0"
            }
        }
    }
#endif
    return QString();
}

QString SerialDeviceResolver::getPortForUsbPath(const QString& usbPath) {
    if (usbPath.isEmpty()) return QString();

#ifdef Q_OS_LINUX
    // 1. Direct check in /dev/serial/by-path/<usbPath>
    QString direct = "/dev/serial/by-path/" + usbPath;
    QFileInfo fi(direct);
    if (fi.exists() && fi.isSymLink()) {
        return QFileInfo(fi.symLinkTarget()).fileName();
    }

    QString cleanLoc = cleanUsbLocation(usbPath);

    // 2. Check /dev/serial/by-path entries by comparing clean USB location
    QDir byPathDir("/dev/serial/by-path");
    if (byPathDir.exists()) {
        const QFileInfoList entries = byPathDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo& f : entries) {
            if (f.fileName() == usbPath) {
                return QFileInfo(f.symLinkTarget()).fileName();
            }
            if (!cleanLoc.isEmpty()) {
                QString entryLoc = cleanUsbLocation(f.fileName());
                if (!entryLoc.isEmpty() && entryLoc == cleanLoc) {
                    return QFileInfo(f.symLinkTarget()).fileName();
                }
            }
        }
    }

    // 3. Check /sys/class/tty devices using boundary regex matching
    if (!cleanLoc.isEmpty()) {
        QRegularExpression sysRegex;
        if (cleanLoc.contains('-')) {
            // cleanLoc is e.g. "1-4" or "1-11.1.1"
            sysRegex.setPattern(QString("/%1[:/]").arg(QRegularExpression::escape(cleanLoc)));
        } else {
            // cleanLoc is e.g. "4" or "11.1.1"
            sysRegex.setPattern(QString("/[0-9]+-%1[:/]").arg(QRegularExpression::escape(cleanLoc)));
        }

        QDir ttyDir("/sys/class/tty");
        const QStringList ttyList = ttyDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& entry : ttyList) {
            if (!entry.startsWith("ttyUSB") && !entry.startsWith("ttyACM")) continue;
            QString canon = QFileInfo(QString("/sys/class/tty/%1/device").arg(entry)).canonicalFilePath();
            if (sysRegex.match(canon).hasMatch()) {
                return entry;
            }
        }
    }
#endif
    return QString();
}

QString SerialDeviceResolver::cleanUsbLocation(const QString& usbPath) {
    if (usbPath.isEmpty()) return QString();

    // Regex match e.g. "pci-0000:00:14.0-usb-0:11.1.1:1.0-port0" or "-usbv2-0:11.2:1.0-"
    static QRegularExpression re(R"(usb[v0-9]*-([0-9.:]+)-port)");
    auto match = re.match(usbPath);
    if (match.hasMatch()) {
        QString val = match.captured(1); // e.g. "0:11.1.1:1.0"
        QStringList parts = val.split(':');
        if (parts.size() >= 2) {
            return parts[1]; // e.g. "11.1.1" or "4"
        }
        return val;
    }

    // Match sysfs e.g. "1-11.1.1:1.0"
    static QRegularExpression reSysfs(R"(([0-9]+-[0-9.]+):)");
    auto matchSysfs = reSysfs.match(usbPath);
    if (matchSysfs.hasMatch()) {
        return matchSysfs.captured(1);
    }

    return usbPath;
}

SerialResolutionResult SerialDeviceResolver::resolvePort(const SessionConfig& config) {
    return resolvePort(config, QSerialPortInfo::availablePorts());
}

SerialResolutionResult SerialDeviceResolver::resolvePort(const SessionConfig& config, const QList<QSerialPortInfo>& availablePorts) {
    SerialResolutionResult result;
    QString expectedPort = config.portName.trimmed();
    QString targetUsbPath = config.serialUsbPath.trimmed();
    QString targetSerial = config.serialSerialNumber.trimmed();
    int targetVid = config.serialVendorId;
    int targetPid = config.serialProductId;
    QString targetDesc = config.serialDescription.trimmed().toLower();

    auto matchesVidPid = [&](const QSerialPortInfo& info) -> bool {
        if (targetVid > 0 && targetPid > 0) {
            if (!info.hasVendorIdentifier() || !info.hasProductIdentifier()) {
                return false;
            }
            return (info.vendorIdentifier() == targetVid && info.productIdentifier() == targetPid);
        }
        return true;
    };

    // =========================================================================
    // 1. STRICT / RESTRICTED MATCHING MODE
    // If serialRequireExactMatch is true, strictly verify the target device
    // according to serialDeviceMatchMode and NEVER fall back to other ports or
    // other connected adapters.
    // =========================================================================
    if (config.serialRequireExactMatch) {
        // --- Branch A: FixedPort ---
        if (config.serialDeviceMatchMode == "FixedPort") {
            const QSerialPortInfo* matchedInfo = nullptr;
            for (const auto& info : availablePorts) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    matchedInfo = &info;
                    break;
                }
            }
            if (!matchedInfo) {
                result.success = false;
                result.reason = SerialMatchReason::FixedPort;
                result.resolvedPortName = expectedPort;
                QString devSummary = formatHardwareSummary(config);
                if (!devSummary.isEmpty()) {
                    result.diagnosticMessage = QString("Connection restricted: Serial port '%1' (%2) was not found.").arg(expectedPort, devSummary);
                } else {
                    result.diagnosticMessage = QString("Connection restricted: Serial port '%1' was not found.").arg(expectedPort);
                }
                return result;
            }

            // Verify hardware descriptors if recorded
            if (targetVid > 0 && targetPid > 0 && matchedInfo->hasVendorIdentifier() && matchedInfo->hasProductIdentifier()) {
                if (!matchesVidPid(*matchedInfo)) {
                    result.success = false;
                    result.reason = SerialMatchReason::MismatchRestricted;
                    result.resolvedPortName = expectedPort;
                    result.diagnosticMessage = QString("Connection restricted: Port '%1' is occupied by a different device (VID:PID %2:%3 %4), expected (VID:PID %5:%6 %7).")
                        .arg(expectedPort)
                        .arg(matchedInfo->vendorIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(matchedInfo->productIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(matchedInfo->description())
                        .arg(targetVid, 4, 16, QChar('0')).toUpper()
                        .arg(targetPid, 4, 16, QChar('0')).toUpper()
                        .arg(config.serialDescription);
                    return result;
                }
            }

            if (!targetSerial.isEmpty() && !isGenericSerialNumber(targetSerial)) {
                if (!matchedInfo->serialNumber().trimmed().isEmpty() &&
                    matchedInfo->serialNumber().trimmed() != targetSerial) {
                    result.success = false;
                    result.reason = SerialMatchReason::MismatchRestricted;
                    result.resolvedPortName = expectedPort;
                    result.diagnosticMessage = QString("Connection restricted: Port '%1' device S/N '%2' does not match expected S/N '%3'.")
                        .arg(expectedPort, matchedInfo->serialNumber().trimmed(), targetSerial);
                    return result;
                }
            }

            result.success = true;
            result.resolvedPortName = matchedInfo->portName();
            result.reason = SerialMatchReason::FixedPort;
            result.deviceTitle = !matchedInfo->description().isEmpty() ? matchedInfo->description() : expectedPort;
            return result;
        }

        // --- Branch B: UsbPath (Track by Physical USB Port) ---
        if (config.serialDeviceMatchMode == "UsbPath") {
            if (targetUsbPath.isEmpty()) {
                result.success = false;
                result.reason = SerialMatchReason::NotFound;
                result.resolvedPortName = expectedPort;
                result.diagnosticMessage = "Connection restricted: No physical USB port path is specified in session configuration.";
                return result;
            }

            QString resolved = getPortForUsbPath(targetUsbPath);
            const QSerialPortInfo* matchedInfo = nullptr;
            if (!resolved.isEmpty()) {
                for (const auto& info : availablePorts) {
                    if (info.portName() == resolved || info.systemLocation() == resolved) {
                        matchedInfo = &info;
                        break;
                    }
                }
            }

            if (!matchedInfo) {
                result.success = false;
                result.reason = SerialMatchReason::MismatchRestricted;
                result.resolvedPortName = expectedPort;
                QString loc = cleanUsbLocation(targetUsbPath);
                QString devSummary = formatHardwareSummary(config);
                if (!devSummary.isEmpty()) {
                    result.diagnosticMessage = QString("Connection restricted: Device '%1' at physical USB port '%2' (%3) was not found.")
                        .arg(devSummary, loc.isEmpty() ? targetUsbPath : loc, targetUsbPath);
                } else {
                    result.diagnosticMessage = QString("Connection restricted: No serial device is connected to physical USB port '%1' (%2).")
                        .arg(loc.isEmpty() ? targetUsbPath : loc, targetUsbPath);
                }
                return result;
            }

            // Verify hardware descriptors of the device occupying this USB socket
            if (targetVid > 0 && targetPid > 0 && matchedInfo->hasVendorIdentifier() && matchedInfo->hasProductIdentifier()) {
                if (!matchesVidPid(*matchedInfo)) {
                    result.success = false;
                    result.reason = SerialMatchReason::MismatchRestricted;
                    result.resolvedPortName = matchedInfo->portName();
                    QString loc = cleanUsbLocation(targetUsbPath);
                    result.diagnosticMessage = QString("Connection restricted: Device at physical USB port '%1' (VID:PID %2:%3 %4) does not match expected device (VID:PID %5:%6 %7).")
                        .arg(loc.isEmpty() ? targetUsbPath : loc)
                        .arg(matchedInfo->vendorIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(matchedInfo->productIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(matchedInfo->description())
                        .arg(targetVid, 4, 16, QChar('0')).toUpper()
                        .arg(targetPid, 4, 16, QChar('0')).toUpper()
                        .arg(config.serialDescription);
                    return result;
                }
            }

            if (!targetSerial.isEmpty() && !isGenericSerialNumber(targetSerial)) {
                if (!matchedInfo->serialNumber().trimmed().isEmpty() &&
                    matchedInfo->serialNumber().trimmed() != targetSerial) {
                    result.success = false;
                    result.reason = SerialMatchReason::MismatchRestricted;
                    result.resolvedPortName = matchedInfo->portName();
                    QString loc = cleanUsbLocation(targetUsbPath);
                    result.diagnosticMessage = QString("Connection restricted: Device at physical USB port '%1' has S/N '%2', expected S/N '%3'.")
                        .arg(loc.isEmpty() ? targetUsbPath : loc, matchedInfo->serialNumber().trimmed(), targetSerial);
                    return result;
                }
            }

            result.success = true;
            result.resolvedPortName = matchedInfo->portName();
            result.reason = SerialMatchReason::UsbPhysicalPath;
            result.deviceTitle = !matchedInfo->description().isEmpty() ? matchedInfo->description() : matchedInfo->portName();
            return result;
        }

        // --- Branch C: HardwareId (Track by Chip Serial Number) ---
        if (config.serialDeviceMatchMode == "HardwareId") {
            if (targetSerial.isEmpty() || isGenericSerialNumber(targetSerial)) {
                // 1. If targetUsbPath is available, resolve via physical USB port
                if (!targetUsbPath.isEmpty()) {
                    QString resolved = getPortForUsbPath(targetUsbPath);
                    for (const auto& info : availablePorts) {
                        if (info.portName() == resolved || info.systemLocation() == resolved) {
                            if (matchesVidPid(info)) {
                                result.success = true;
                                result.resolvedPortName = info.portName();
                                result.reason = SerialMatchReason::UsbPhysicalPath;
                                result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                                return result;
                            }
                        }
                    }
                }

                // 2. If targetVid > 0 && targetPid > 0, match by unique VID/PID
                if (targetVid > 0 && targetPid > 0) {
                    QList<QSerialPortInfo> vidMatches;
                    for (const auto& info : availablePorts) {
                        if (matchesVidPid(info)) {
                            vidMatches.append(info);
                        }
                    }
                    if (vidMatches.size() == 1) {
                        const auto& match = vidMatches.first();
                        result.success = true;
                        result.resolvedPortName = match.portName();
                        result.reason = SerialMatchReason::VidPidAndDescription;
                        result.deviceTitle = !match.description().isEmpty() ? match.description() : match.portName();
                        return result;
                    } else if (vidMatches.size() > 1) {
                        // Disambiguate identical twins by targetUsbPath
                        if (!targetUsbPath.isEmpty()) {
                            for (const auto& info : vidMatches) {
                                QString portPath = getUsbPathForPort(info.portName());
                                if (portPath == targetUsbPath || cleanUsbLocation(portPath) == cleanUsbLocation(targetUsbPath)) {
                                    result.success = true;
                                    result.resolvedPortName = info.portName();
                                    result.reason = SerialMatchReason::UsbPhysicalPath;
                                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                                    return result;
                                }
                            }
                        }
                        // Disambiguate by expectedPort
                        for (const auto& info : vidMatches) {
                            if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                                result.success = true;
                                result.resolvedPortName = info.portName();
                                result.reason = SerialMatchReason::LastKnownPortFallback;
                                result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                                return result;
                            }
                        }
                        result.success = false;
                        result.reason = SerialMatchReason::MismatchRestricted;
                        result.resolvedPortName = expectedPort;
                        result.diagnosticMessage = QString("Connection restricted: Ambiguous device match. %1 connected devices match VID:PID %2:%3. Please use 'Track by Physical USB Port' to bind to a specific socket.")
                            .arg(vidMatches.size())
                            .arg(targetVid, 4, 16, QChar('0')).toUpper()
                            .arg(targetPid, 4, 16, QChar('0')).toUpper();
                        return result;
                    }
                }

                // 3. Fallback to expectedPort ONLY IF matchesVidPid
                if (!expectedPort.isEmpty()) {
                    for (const auto& info : availablePorts) {
                        if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                            if (matchesVidPid(info)) {
                                result.success = true;
                                result.resolvedPortName = info.portName();
                                result.reason = SerialMatchReason::LastKnownPortFallback;
                                result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                                return result;
                            } else {
                                result.success = false;
                                result.reason = SerialMatchReason::MismatchRestricted;
                                result.resolvedPortName = expectedPort;
                                result.diagnosticMessage = QString("Connection restricted: Port '%1' is occupied by a different device (VID:PID %2:%3 %4), expected (VID:PID %5:%6 %7).")
                                    .arg(expectedPort)
                                    .arg(info.vendorIdentifier(), 4, 16, QChar('0')).toUpper()
                                    .arg(info.productIdentifier(), 4, 16, QChar('0')).toUpper()
                                    .arg(info.description())
                                    .arg(targetVid, 4, 16, QChar('0')).toUpper()
                                    .arg(targetPid, 4, 16, QChar('0')).toUpper()
                                    .arg(config.serialDescription);
                                return result;
                            }
                        }
                    }
                    result.success = false;
                    result.reason = SerialMatchReason::NotFound;
                    result.resolvedPortName = expectedPort;
                    QString devName = formatHardwareSummary(config);
                    QString vidPidStr = (targetVid > 0 && targetPid > 0)
                        ? QString(" (VID:PID %1:%2)").arg(targetVid, 4, 16, QChar('0')).toUpper().arg(targetPid, 4, 16, QChar('0')).toUpper()
                        : "";
                    if (!devName.isEmpty()) {
                        result.diagnosticMessage = QString("Connection restricted: Serial device '%1'%2 (last known port: '%3') was not found.")
                            .arg(devName, vidPidStr, expectedPort);
                    } else {
                        result.diagnosticMessage = QString("Connection restricted: Serial port '%1' was not found.").arg(expectedPort);
                    }
                    return result;
                }

                result.success = false;
                result.reason = SerialMatchReason::MismatchRestricted;
                result.resolvedPortName = expectedPort;
                result.diagnosticMessage = "Connection restricted: No unique serial number is recorded for this session. Please use 'Track by Physical USB Port'.";
                return result;
            }

            // Case C.2: Unique serial number is specified
            QList<QSerialPortInfo> serialMatches;
            for (const auto& info : availablePorts) {
                if (!info.serialNumber().trimmed().isEmpty() &&
                    info.serialNumber().trimmed() == targetSerial) {
                    serialMatches.append(info);
                }
            }

            if (serialMatches.isEmpty()) {
                result.success = false;
                result.reason = SerialMatchReason::NotFound;
                result.resolvedPortName = expectedPort;
                QString devName = formatHardwareSummary(config);
                if (devName.isEmpty()) devName = expectedPort;
                QString vidPidStr = (targetVid > 0 && targetPid > 0)
                    ? QString(" (VID:PID %1:%2)").arg(targetVid, 4, 16, QChar('0')).toUpper().arg(targetPid, 4, 16, QChar('0')).toUpper()
                    : "";
                result.diagnosticMessage = QString("Connection restricted: Serial device '%1' with S/N '%2'%3 was not found.")
                    .arg(devName, targetSerial, vidPidStr);
                return result;
            }

            if (serialMatches.size() == 1) {
                const auto& match = serialMatches.first();
                if (!matchesVidPid(match)) {
                    result.success = false;
                    result.reason = SerialMatchReason::MismatchRestricted;
                    result.resolvedPortName = match.portName();
                    result.diagnosticMessage = QString("Connection restricted: Device with S/N '%1' has VID:PID %2:%3, expected %4:%5.")
                        .arg(targetSerial)
                        .arg(match.vendorIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(match.productIdentifier(), 4, 16, QChar('0')).toUpper()
                        .arg(targetVid, 4, 16, QChar('0')).toUpper()
                        .arg(targetPid, 4, 16, QChar('0')).toUpper();
                    return result;
                }

                result.success = true;
                result.resolvedPortName = match.portName();
                result.reason = SerialMatchReason::ExactSerialNumber;
                result.deviceTitle = !match.description().isEmpty() ? match.description() : match.portName();
                return result;
            }

            // Multiple matches sharing same serial number
            // Disambiguate using targetUsbPath
            if (!targetUsbPath.isEmpty()) {
                for (const auto& info : serialMatches) {
                    QString portPath = getUsbPathForPort(info.portName());
                    if (portPath == targetUsbPath || cleanUsbLocation(portPath) == cleanUsbLocation(targetUsbPath)) {
                        if (matchesVidPid(info)) {
                            result.success = true;
                            result.resolvedPortName = info.portName();
                            result.reason = SerialMatchReason::UsbPhysicalPath;
                            result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                            return result;
                        }
                    }
                }
            }

            // Disambiguate using last known portName
            for (const auto& info : serialMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    if (matchesVidPid(info)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::ExactSerialNumber;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }

            // Ambiguous
            result.success = false;
            result.reason = SerialMatchReason::MismatchRestricted;
            result.resolvedPortName = expectedPort;
            result.diagnosticMessage = QString("Connection restricted: Ambiguous device match. %1 connected devices share serial number '%2'. Please use 'Track by Physical USB Port' to bind to a specific socket.")
                .arg(serialMatches.size()).arg(targetSerial);
            return result;
        }
    }

    // =========================================================================
    // 2. RELAXED FALLBACK MATCHING (When serialRequireExactMatch is false)
    // =========================================================================

    // 1. If mode is explicitly set to "FixedPort"
    if (config.serialDeviceMatchMode == "FixedPort") {
        result.resolvedPortName = expectedPort;
        result.reason = SerialMatchReason::FixedPort;
        result.deviceTitle = expectedPort;

        bool exists = false;
        for (const auto& info : availablePorts) {
            if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                if (matchesVidPid(info)) {
                    exists = true;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : expectedPort;
                    break;
                }
            }
        }
        result.success = exists || expectedPort.isEmpty();
        if (!result.success) {
            result.diagnosticMessage = QString("Serial port '%1' was not found or is occupied by a different device.").arg(expectedPort);
        }
        return result;
    }

    // 2. If mode is "UsbPath" (Physical USB Port) OR if serial number is generic/empty:
    if (config.serialDeviceMatchMode == "UsbPath" || isGenericSerialNumber(targetSerial)) {
        if (!targetUsbPath.isEmpty()) {
            QString resolved = getPortForUsbPath(targetUsbPath);
            if (!resolved.isEmpty()) {
                for (const auto& info : availablePorts) {
                    if (info.portName() == resolved || info.systemLocation() == resolved) {
                        if (matchesVidPid(info)) {
                            result.success = true;
                            result.resolvedPortName = info.portName();
                            result.reason = SerialMatchReason::UsbPhysicalPath;
                            result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                            return result;
                        }
                    }
                }
            }
        }
    }

    // 3. Match by Hardware Serial Number (when S/N is present and not generic)
    if (!targetSerial.isEmpty()) {
        QList<QSerialPortInfo> serialMatches;
        for (const auto& info : availablePorts) {
            if (!info.serialNumber().trimmed().isEmpty() &&
                info.serialNumber().trimmed() == targetSerial &&
                matchesVidPid(info)) {
                serialMatches.append(info);
            }
        }

        if (serialMatches.size() == 1) {
            const auto& match = serialMatches.first();
            result.success = true;
            result.resolvedPortName = match.portName();
            result.reason = SerialMatchReason::ExactSerialNumber;
            result.deviceTitle = !match.description().isEmpty() ? match.description() : match.portName();
            return result;
        } else if (serialMatches.size() > 1) {
            if (!targetUsbPath.isEmpty()) {
                for (const auto& info : serialMatches) {
                    QString portPath = getUsbPathForPort(info.portName());
                    if (portPath == targetUsbPath || cleanUsbLocation(portPath) == cleanUsbLocation(targetUsbPath)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::UsbPhysicalPath;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }
            for (const auto& info : serialMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::ExactSerialNumber;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
            const auto& first = serialMatches.first();
            result.success = true;
            result.resolvedPortName = first.portName();
            result.reason = SerialMatchReason::ExactSerialNumber;
            result.deviceTitle = !first.description().isEmpty() ? first.description() : first.portName();
            return result;
        }
    }

    // 4. Match by Physical USB Port Path (if not already matched)
    if (!targetUsbPath.isEmpty()) {
        QString resolved = getPortForUsbPath(targetUsbPath);
        if (!resolved.isEmpty()) {
            for (const auto& info : availablePorts) {
                if (info.portName() == resolved || info.systemLocation() == resolved) {
                    if (matchesVidPid(info)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::UsbPhysicalPath;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }
        }
    }

    // 5. Match by USB Vendor ID & Product ID
    if (targetVid > 0 && targetPid > 0) {
        QList<QSerialPortInfo> vidPidMatches;
        for (const auto& info : availablePorts) {
            if (matchesVidPid(info)) {
                vidPidMatches.append(info);
            }
        }

        if (vidPidMatches.size() == 1) {
            const auto& match = vidPidMatches.first();
            result.success = true;
            result.resolvedPortName = match.portName();
            result.reason = SerialMatchReason::VidPidAndDescription;
            result.deviceTitle = !match.description().isEmpty() ? match.description() : match.portName();
            return result;
        } else if (vidPidMatches.size() > 1) {
            if (!targetUsbPath.isEmpty()) {
                for (const auto& info : vidPidMatches) {
                    QString portPath = getUsbPathForPort(info.portName());
                    if (portPath == targetUsbPath || cleanUsbLocation(portPath) == cleanUsbLocation(targetUsbPath)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::UsbPhysicalPath;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }
            for (const auto& info : vidPidMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::VidPidAndDescription;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
            for (const auto& info : vidPidMatches) {
                if (!targetDesc.isEmpty() && info.description().trimmed().toLower() == targetDesc) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::VidPidAndDescription;
                    result.deviceTitle = info.description();
                    return result;
                }
            }
            const auto& first = vidPidMatches.first();
            result.success = true;
            result.resolvedPortName = first.portName();
            result.reason = SerialMatchReason::VidPidOnly;
            result.deviceTitle = !first.description().isEmpty() ? first.description() : first.portName();
            return result;
        }
    }

    // 6. Linux persistent symlinks (/dev/serial/by-id/ or by-path/)
#ifdef Q_OS_LINUX
    if (expectedPort.startsWith("/dev/serial/by-id/") || expectedPort.startsWith("/dev/serial/by-path/")) {
        if (QFile::exists(expectedPort)) {
            result.success = true;
            result.resolvedPortName = expectedPort;
            result.reason = SerialMatchReason::LinuxByPathOrId;
            result.deviceTitle = expectedPort;
            return result;
        }
    }
#endif

    // 7. Fallback to last known portName ONLY IF it matches target VID/PID
    if (!expectedPort.isEmpty()) {
        for (const auto& info : availablePorts) {
            if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                if (matchesVidPid(info)) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::LastKnownPortFallback;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
        }
    }

    // 8. Device not found. Build detailed diagnostic message
    result.success = false;
    result.reason = SerialMatchReason::NotFound;
    result.resolvedPortName = expectedPort;

    QString devName = formatHardwareSummary(config);
    if (devName.isEmpty()) devName = expectedPort;

    QStringList currentPortsSummary;
    for (const auto& info : availablePorts) {
        currentPortsSummary.append(formatPortDisplay(info));
    }

    if (currentPortsSummary.isEmpty()) {
        result.diagnosticMessage = QString("Serial device '%1' was not found (no serial ports currently connected).").arg(devName);
    } else {
        result.diagnosticMessage = QString("Serial device '%1' was not found.\nCurrently available ports:\n  • %2")
            .arg(devName, currentPortsSummary.join("\n  • "));
    }

    return result;
}

QString SerialDeviceResolver::formatPortDisplay(const QSerialPortInfo& info) {
    QString text = info.portName();
    QStringList details;
    if (!info.description().isEmpty()) {
        details << info.description();
    }

    QString usbPath = getUsbPathForPort(info.portName());
    QString cleanLoc = cleanUsbLocation(usbPath);
    if (!cleanLoc.isEmpty()) {
        details << QString("USB Port: %1").arg(cleanLoc);
    }

    if (!info.serialNumber().trimmed().isEmpty()) {
        details << QString("S/N: %1").arg(info.serialNumber().trimmed());
    } else if (info.hasVendorIdentifier() && info.hasProductIdentifier()) {
        details << QString("%1:%2")
            .arg(info.vendorIdentifier(), 4, 16, QChar('0')).toUpper()
            .arg(info.productIdentifier(), 4, 16, QChar('0')).toUpper();
    }
    if (!details.isEmpty()) {
        text += QString(" — %1").arg(details.join(" | "));
    }
    return text;
}

QString SerialDeviceResolver::formatHardwareSummary(const QSerialPortInfo& info) {
    QStringList parts;
    if (!info.description().isEmpty()) {
        parts << info.description();
    } else if (!info.manufacturer().isEmpty()) {
        parts << info.manufacturer();
    }

    QString usbPath = getUsbPathForPort(info.portName());
    QString cleanLoc = cleanUsbLocation(usbPath);
    if (!cleanLoc.isEmpty()) {
        parts << QString("USB: %1").arg(cleanLoc);
    }

    if (!info.serialNumber().trimmed().isEmpty()) {
        parts << QString("S/N: %1").arg(info.serialNumber().trimmed());
    } else if (info.hasVendorIdentifier() && info.hasProductIdentifier()) {
        parts << QString("%1:%2")
            .arg(info.vendorIdentifier(), 4, 16, QChar('0')).toUpper()
            .arg(info.productIdentifier(), 4, 16, QChar('0')).toUpper();
    }
    return parts.join(" — ");
}

QString SerialDeviceResolver::formatHardwareSummary(const SessionConfig& config) {
    QStringList parts;
    if (!config.serialDescription.isEmpty()) {
        parts << config.serialDescription;
    } else if (!config.serialManufacturer.isEmpty()) {
        parts << config.serialManufacturer;
    }

    QString cleanLoc = cleanUsbLocation(config.serialUsbPath);
    if (!cleanLoc.isEmpty()) {
        parts << QString("USB: %1").arg(cleanLoc);
    }

    if (!config.serialSerialNumber.trimmed().isEmpty()) {
        parts << QString("S/N: %1").arg(config.serialSerialNumber.trimmed());
    } else if (config.serialVendorId > 0 && config.serialProductId > 0) {
        parts << QString("%1:%2")
            .arg(config.serialVendorId, 4, 16, QChar('0')).toUpper()
            .arg(config.serialProductId, 4, 16, QChar('0')).toUpper();
    }
    return parts.join(" — ");
}

} // namespace NiceTerm
