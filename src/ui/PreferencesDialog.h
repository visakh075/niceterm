#ifndef NICETERM_PREFERENCESDIALOG_H
#define NICETERM_PREFERENCESDIALOG_H

#include <QDialog>
#include <QTabWidget>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QToolButton>
#include <QPushButton>
#include <QLabel>
#include <QMap>
#include <QVector>
#include "Theme.h"
#include "../core/AppConfig.h"

namespace NiceTerm {

enum class PreferencesTab {
    General = 0,
    Appearance = 1,
    Terminal = 2,
    Logging = 3
};

class ColorButton : public QPushButton {
    Q_OBJECT
public:
    explicit ColorButton(const QString& colorHex, QWidget* parent = nullptr);
    QString colorHex() const { return m_colorHex; }
    void setColorHex(const QString& hex);

signals:
    void colorChanged(const QString& hex);

private slots:
    void onClicked();

private:
    void updateAppearance();
    QString m_colorHex;
};

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget* parent = nullptr, PreferencesTab initialTab = PreferencesTab::General);

    void setCurrentTab(PreferencesTab tab);

signals:
    void preferencesApplied();

private slots:
    // Preset & theme slots
    void onPresetChanged(int index);
    void onResetToPreset();
    void onImportThemeJson();
    void onExportThemeJson();

    // General slots
    void onBrowseSessionsFile();
    void onBrowseSshBinary();
    void onSshModeChanged(int index);

    // Logging slots
    void onBrowseLogDirectory();
    void onOpenLogDirectory();
    void onTimestampFormatChanged(const QString& format);

    // Dialog action slots
    void onApplyLive();
    void onSaveAsDefault();
    void onOk();
    void onCancel();
    void updatePreview();

private:
    void setupUi();
    void populatePresets();
    void syncUiFromWorkingConfig();
    void syncWorkingConfigFromUi();
    void markCustomTheme();

    QWidget* createGeneralTab();
    QWidget* createAppearanceTab();
    QWidget* createTerminalTab();
    QWidget* createLoggingTab();
    QWidget* createUiPreviewGroup(QWidget* parent);
    QWidget* createTerminalPreviewGroup(QWidget* parent);

    QTabWidget* m_tabWidget = nullptr;

    // Working copies for non-destructive editing & cancel
    ThemeColors m_originalThemeColors;
    ThemeColors m_workingThemeColors;
    bool m_appliedLive = false;

    LoggingConfig m_workingLogging;
    QString m_workingSessionConfigPath;
    QString m_workingSshMode;
    QString m_workingCustomSshPath;

    // Tab 1: General (Sessions & SSH)
    QLineEdit* m_sessionsFileEdit = nullptr;
    QToolButton* m_browseSessionsBtn = nullptr;
    QComboBox* m_sshModeCombo = nullptr;
    QLineEdit* m_customSshEdit = nullptr;
    QToolButton* m_browseSshBtn = nullptr;
    QLabel* m_sshStatusLabel = nullptr;
    QLabel* m_sftpStatusLabel = nullptr;

    // Tab 2: Appearance & Theme
    QComboBox* m_presetCombo = nullptr;
    QPushButton* m_resetPresetBtn = nullptr;
    QPushButton* m_importThemeBtn = nullptr;
    QPushButton* m_exportThemeBtn = nullptr;

    QComboBox* m_guiFontFamilyCombo = nullptr;
    QSpinBox* m_guiFontSizeSpin = nullptr;
    QComboBox* m_guiFontWeightCombo = nullptr;
    QSpinBox* m_borderRadiusSpin = nullptr;
    QMap<QString, ColorButton*> m_uiColorButtons;

    // Tab 3: Terminal
    QComboBox* m_terminalFontFamilyCombo = nullptr;
    QSpinBox* m_terminalFontSizeSpin = nullptr;
    QDoubleSpinBox* m_terminalLineSpacingSpin = nullptr;

    ColorButton* m_termBgBtn = nullptr;
    ColorButton* m_termFgBtn = nullptr;
    ColorButton* m_termCursorBtn = nullptr;
    QComboBox* m_termCursorShapeCombo = nullptr;
    QCheckBox* m_termCursorBlinkCheck = nullptr;
    ColorButton* m_termSelectionBgBtn = nullptr;
    QVector<ColorButton*> m_ansiButtons;

    // Tab 4: Logging
    QLineEdit* m_logDirEdit = nullptr;
    QToolButton* m_browseLogDirBtn = nullptr;
    QToolButton* m_openLogDirBtn = nullptr;
    QComboBox* m_logModeCombo = nullptr;
    QLineEdit* m_timestampEdit = nullptr;
    QLabel* m_timestampPreviewLabel = nullptr;
    QLineEdit* m_patternEdit = nullptr;
    QCheckBox* m_autoLogCheck = nullptr;
    QCheckBox* m_logAppendCheck = nullptr;

    // Preview
    QWidget* m_uiPreviewWidget = nullptr;
    QLabel* m_previewTabLabel = nullptr;
    QPushButton* m_previewButton = nullptr;
    QLabel* m_previewStatusDot = nullptr;
    QLabel* m_terminalPreviewLabel = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_PREFERENCESDIALOG_H
