#ifndef NICETERM_THEMESETTINGSDIALOG_H
#define NICETERM_THEMESETTINGSDIALOG_H

#include "PreferencesDialog.h"

namespace NiceTerm {

// Backward compatibility alias: ThemeSettingsDialog forwards to PreferencesDialog on the Appearance tab
class ThemeSettingsDialog : public PreferencesDialog {
    Q_OBJECT
public:
    explicit ThemeSettingsDialog(QWidget* parent = nullptr)
        : PreferencesDialog(parent, PreferencesTab::Appearance) {}
};

} // namespace NiceTerm

#endif // NICETERM_THEMESETTINGSDIALOG_H
