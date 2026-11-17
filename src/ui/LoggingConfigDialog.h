#ifndef NICETERM_LOGGINGCONFIGDIALOG_H
#define NICETERM_LOGGINGCONFIGDIALOG_H

#include "PreferencesDialog.h"

namespace NiceTerm {

// Backward compatibility alias: LoggingConfigDialog forwards to PreferencesDialog on the Logging tab
class LoggingConfigDialog : public PreferencesDialog {
    Q_OBJECT
public:
    explicit LoggingConfigDialog(QWidget* parent = nullptr)
        : PreferencesDialog(parent, PreferencesTab::Logging) {}
};

} // namespace NiceTerm

#endif // NICETERM_LOGGINGCONFIGDIALOG_H
