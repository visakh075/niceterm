#ifndef NICETERM_SERIALDEVICERESOLVER_H
#define NICETERM_SERIALDEVICERESOLVER_H

#include "../core/SessionConfig.h"
#include <QSerialPortInfo>
#include <QString>
#include <QStringList>
#include <QList>

namespace NiceTerm {

enum class SerialMatchReason {
    FixedPort,
    ExactSerialNumber,
    VidPidAndDescription,
    VidPidOnly,
    LinuxByPathOrId,
    LastKnownPortFallback,
    NotFound
};

struct SerialResolutionResult {
    bool success = false;
    QString resolvedPortName;
    SerialMatchReason reason = SerialMatchReason::NotFound;
    QString deviceTitle;
    QString diagnosticMessage;
};

class SerialDeviceResolver {
public:
    // Resolves the physical serial port for the given session config
    static SerialResolutionResult resolvePort(const SessionConfig& config);

    // Overload allowing explicit port list (used by unit tests and dialogs)
    static SerialResolutionResult resolvePort(const SessionConfig& config, const QList<QSerialPortInfo>& availablePorts);

    // Formats a friendly label for UI comboboxes: e.g. "ttyUSB1 — FT232R USB UART (S/N: A50285BI)"
    static QString formatPortDisplay(const QSerialPortInfo& info);

    // Formats hardware metadata summary
    static QString formatHardwareSummary(const QSerialPortInfo& info);
    static QString formatHardwareSummary(const SessionConfig& config);
};

} // namespace NiceTerm

#endif // NICETERM_SERIALDEVICERESOLVER_H
