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

    // Check partial substring match in /dev/serial/by-path/
    QDir byPathDir("/dev/serial/by-path");
    if (byPathDir.exists()) {
        const QFileInfoList entries = byPathDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo& f : entries) {
            if (f.fileName() == usbPath || f.fileName().contains(usbPath) || usbPath.contains(f.fileName())) {
                return QFileInfo(f.symLinkTarget()).fileName();
            }
        }
    }

    // 2. Check /sys/class/tty devices
    QDir ttyDir("/sys/class/tty");
    const QStringList ttyList = ttyDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : ttyList) {
        if (!entry.startsWith("ttyUSB") && !entry.startsWith("ttyACM")) continue;
        QString canon = QFileInfo(QString("/sys/class/tty/%1/device").arg(entry)).canonicalFilePath();
        if (canon.contains(usbPath) || (!cleanUsbLocation(usbPath).isEmpty() && canon.contains(cleanUsbLocation(usbPath)))) {
            return entry;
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
            return parts[1]; // e.g. "11.1.1" or "11.2"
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

    // 1. If mode is explicitly set to "FixedPort", use portName directly without searching
    if (config.serialDeviceMatchMode == "FixedPort") {
        result.resolvedPortName = expectedPort;
        result.reason = SerialMatchReason::FixedPort;
        result.deviceTitle = expectedPort;

        bool exists = false;
        for (const auto& info : availablePorts) {
            if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                exists = true;
                break;
            }
        }
        result.success = exists || expectedPort.isEmpty();
        if (!result.success) {
            result.diagnosticMessage = QString("Serial port '%1' was not found.").arg(expectedPort);
        }
        return result;
    }

    QString targetUsbPath = config.serialUsbPath.trimmed();
    QString targetSerial = config.serialSerialNumber.trimmed();
    int targetVid = config.serialVendorId;
    int targetPid = config.serialProductId;
    QString targetDesc = config.serialDescription.trimmed().toLower();

    // 2. If mode is "UsbPath" (Physical USB Port) OR if the serial number is generic (e.g. "0001") or empty:
    // Resolve via Physical USB Port Topology
    if (config.serialDeviceMatchMode == "UsbPath" || isGenericSerialNumber(targetSerial)) {
        if (!targetUsbPath.isEmpty()) {
            QString resolved = getPortForUsbPath(targetUsbPath);
            if (!resolved.isEmpty()) {
                // Verify this resolved port is currently present in availablePorts
                for (const auto& info : availablePorts) {
                    if (info.portName() == resolved || info.systemLocation() == resolved) {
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

    // 3. Match by Hardware Serial Number (when S/N is present and not generic)
    if (!targetSerial.isEmpty()) {
        QList<QSerialPortInfo> serialMatches;
        for (const auto& info : availablePorts) {
            if (!info.serialNumber().trimmed().isEmpty() &&
                info.serialNumber().trimmed() == targetSerial) {
                serialMatches.append(info);
            }
        }

        if (serialMatches.size() == 1) {
            // Unambiguous 100% unique match
            const auto& match = serialMatches.first();
            result.success = true;
            result.resolvedPortName = match.portName();
            result.reason = SerialMatchReason::ExactSerialNumber;
            result.deviceTitle = !match.description().isEmpty() ? match.description() : match.portName();
            return result;
        } else if (serialMatches.size() > 1) {
            // Multiple devices with the same serial number (e.g. multiple CP2102s with "0001")!
            // Disambiguate using targetUsbPath first
            if (!targetUsbPath.isEmpty()) {
                for (const auto& info : serialMatches) {
                    QString portPath = getUsbPathForPort(info.portName());
                    if (portPath == targetUsbPath || portPath.contains(targetUsbPath) || targetUsbPath.contains(portPath)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::UsbPhysicalPath;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }
            // Disambiguate using last known portName
            for (const auto& info : serialMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::ExactSerialNumber;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
            // Fallback to first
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
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::UsbPhysicalPath;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
        }
    }

    // 5. Match by USB Vendor ID & Product ID
    if (targetVid > 0 && targetPid > 0) {
        QList<QSerialPortInfo> vidPidMatches;
        for (const auto& info : availablePorts) {
            if (info.hasVendorIdentifier() && info.hasProductIdentifier() &&
                info.vendorIdentifier() == targetVid &&
                info.productIdentifier() == targetPid) {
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
            // Disambiguate with USB Path
            if (!targetUsbPath.isEmpty()) {
                for (const auto& info : vidPidMatches) {
                    QString portPath = getUsbPathForPort(info.portName());
                    if (portPath == targetUsbPath || portPath.contains(targetUsbPath) || targetUsbPath.contains(portPath)) {
                        result.success = true;
                        result.resolvedPortName = info.portName();
                        result.reason = SerialMatchReason::UsbPhysicalPath;
                        result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                        return result;
                    }
                }
            }
            // Disambiguate with last known portName
            for (const auto& info : vidPidMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::VidPidAndDescription;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
            // Disambiguate with description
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

    // 7. Fallback to last known portName if present
    if (!expectedPort.isEmpty()) {
        for (const auto& info : availablePorts) {
            if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                result.success = true;
                result.resolvedPortName = info.portName();
                result.reason = SerialMatchReason::LastKnownPortFallback;
                result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                return result;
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
