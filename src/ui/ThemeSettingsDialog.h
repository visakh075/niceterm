#ifndef NICETERM_THEMESETTINGSDIALOG_H
#define NICETERM_THEMESETTINGSDIALOG_H

#include <QDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QTabWidget>
#include <QMap>
#include <QVector>
#include "Theme.h"

namespace NiceTerm {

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

class ThemeSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit ThemeSettingsDialog(QWidget* parent = nullptr);

signals:
    void themeApplied();

private slots:
    void onPresetChanged(int index);
    void onResetToPreset();
    void onImportJson();
    void onExportJson();
    void onApplyLive();
    void onSaveAsDefault();
    void onOk();
    void onCancel();
    void updatePreview();

private:
    void setupUi();
    void populatePresets();
    void populateFonts();
    void syncUiFromWorkingColors();
    void syncWorkingColorsFromUi();
    QWidget* createUiTab();
    QWidget* createTerminalTab();
    QWidget* createAnsiTab();
    QWidget* createPreviewPanel();

    ThemeColors m_originalColors;
    ThemeColors m_workingColors;

    // Top Bar
    QComboBox* m_presetCombo = nullptr;
    QPushButton* m_resetPresetBtn = nullptr;
    QPushButton* m_importBtn = nullptr;
    QPushButton* m_exportBtn = nullptr;

    // UI Tab
    QComboBox* m_guiFontFamilyCombo = nullptr;
    QSpinBox* m_guiFontSizeSpin = nullptr;
    QComboBox* m_guiFontWeightCombo = nullptr;
    QSpinBox* m_borderRadiusSpin = nullptr;
    QMap<QString, ColorButton*> m_uiColorButtons;

    // Terminal Tab
    QComboBox* m_terminalFontFamilyCombo = nullptr;
    QSpinBox* m_terminalFontSizeSpin = nullptr;
    QDoubleSpinBox* m_terminalLineSpacingSpin = nullptr;

    ColorButton* m_termBgBtn = nullptr;
    ColorButton* m_termFgBtn = nullptr;
    ColorButton* m_termCursorBtn = nullptr;
    QComboBox* m_termCursorShapeCombo = nullptr;
    QCheckBox* m_termCursorBlinkCheck = nullptr;
    ColorButton* m_termSelectionBgBtn = nullptr;

    // ANSI Tab
    QVector<ColorButton*> m_ansiButtons;

    // Preview
    QWidget* m_uiPreviewWidget = nullptr;
    QWidget* m_terminalPreviewWidget = nullptr;
    QLabel* m_previewTabLabel = nullptr;
    QPushButton* m_previewButton = nullptr;
    QLabel* m_previewStatusDot = nullptr;
    QLabel* m_terminalPreviewLabel = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_THEMESETTINGSDIALOG_H
