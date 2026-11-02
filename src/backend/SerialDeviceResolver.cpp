#include "SerialDeviceResolver.h"
#include <QFile>

namespace NiceTerm {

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

    // 2. HardwareId matching mode:
    QString targetSerial = config.serialSerialNumber.trimmed();
    int targetVid = config.serialVendorId;
    int targetPid = config.serialProductId;
    QString targetDesc = config.serialDescription.trimmed().toLower();

    // Tier 1: Match by exact hardware serial number
    if (!targetSerial.isEmpty()) {
        for (const auto& info : availablePorts) {
            if (!info.serialNumber().trimmed().isEmpty() &&
                info.serialNumber().trimmed() == targetSerial) {
                result.success = true;
                result.resolvedPortName = info.portName();
                result.reason = SerialMatchReason::ExactSerialNumber;
                result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                return result;
            }
        }
    }

    // Tier 2: Match by USB Vendor ID & Product ID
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
            // Multiple devices with identical VID:PID.
            // First check if one matches description AND last known portName
            for (const auto& info : vidPidMatches) {
                if (info.portName() == expectedPort || info.systemLocation() == expectedPort) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::VidPidAndDescription;
                    result.deviceTitle = !info.description().isEmpty() ? info.description() : info.portName();
                    return result;
                }
            }
            // Next check if one matches description
            for (const auto& info : vidPidMatches) {
                if (!targetDesc.isEmpty() && info.description().trimmed().toLower() == targetDesc) {
                    result.success = true;
                    result.resolvedPortName = info.portName();
                    result.reason = SerialMatchReason::VidPidAndDescription;
                    result.deviceTitle = info.description();
                    return result;
                }
            }
            // Default to first match
            const auto& first = vidPidMatches.first();
            result.success = true;
            result.resolvedPortName = first.portName();
            result.reason = SerialMatchReason::VidPidOnly;
            result.deviceTitle = !first.description().isEmpty() ? first.description() : first.portName();
            return result;
        }
    }

    // Tier 3: Linux persistent symlinks (/dev/serial/by-id/ or by-path/)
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

    // Tier 4: Fallback to last known portName if present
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

    // Tier 5: Device not found. Build diagnostic message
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
