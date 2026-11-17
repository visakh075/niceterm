#include "ThemeSettingsDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QColorDialog>
#include <QFileDialog>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDialogButtonBox>
#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include "IconHelper.h"

namespace NiceTerm {

// ============================================================================
// ColorButton Implementation
// ============================================================================

ColorButton::ColorButton(const QString& colorHex, QWidget* parent)
    : QPushButton(parent), m_colorHex(colorHex.trimmed())
{
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMinimumHeight(28);
    connect(this, &QPushButton::clicked, this, &ColorButton::onClicked);
    updateAppearance();
}

void ColorButton::setColorHex(const QString& hex) {
    if (m_colorHex != hex) {
        m_colorHex = hex.trimmed();
        updateAppearance();
        emit colorChanged(m_colorHex);
    }
}

void ColorButton::updateAppearance() {
    QColor col(m_colorHex);
    if (!col.isValid()) {
        col = QColor("#888888");
    }

    // Generate color swatch icon
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor("#555555"), 1));
        p.setBrush(col);
        p.drawRoundedRect(QRectF(1, 1, 16, 16), 3, 3);
    }

    setIcon(QIcon(pixmap));
    setIconSize(QSize(18, 18));
    setText(m_colorHex.toUpper());
    setStyleSheet(
        "QPushButton {"
        "  text-align: left;"
        "  padding: 4px 8px;"
        "  border: 1px solid #3f3f46;"
        "  border-radius: 4px;"
        "  background-color: #27272a;"
        "  color: #e4e4e7;"
        "  font-family: monospace;"
        "  font-size: 11px;"
        "}"
        "QPushButton:hover {"
        "  border-color: #3b82f6;"
        "  background-color: #323238;"
        "}"
    );
}

void ColorButton::onClicked() {
    QColor initial(m_colorHex);
    QColor chosen = QColorDialog::getColor(initial, this, "Choose Color", QColorDialog::ShowAlphaChannel);
    if (chosen.isValid()) {
        QString newHex;
        if (chosen.alpha() < 255) {
            newHex = chosen.name(QColor::HexArgb);
        } else {
            newHex = chosen.name(QColor::HexRgb);
        }
        setColorHex(newHex);
    }
}

// ============================================================================
// ThemeSettingsDialog Implementation
// ============================================================================

ThemeSettingsDialog::ThemeSettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Theme & Appearance Customizer");
    setMinimumSize(880, 680);
    resize(920, 720);

    m_originalColors = Theme::colors();
    m_workingColors = m_originalColors;

    setupUi();
    syncUiFromWorkingColors();
    updatePreview();
}

void ThemeSettingsDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(12);

    // 1. Top Bar: Preset Selector, Import/Export
    auto topBar = new QWidget(this);
    auto topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(8);

    auto presetLabel = new QLabel("Theme Preset:", topBar);
    presetLabel->setStyleSheet("font-weight: bold; font-size: 12px;");
    topLayout->addWidget(presetLabel);

    m_presetCombo = new QComboBox(topBar);
    m_presetCombo->setMinimumWidth(180);
    populatePresets();
    topLayout->addWidget(m_presetCombo);

    m_resetPresetBtn = new QPushButton("Reset to Preset", topBar);
    m_resetPresetBtn->setIcon(IconHelper::refreshIcon(QColor("#a1a1aa")));
    topLayout->addWidget(m_resetPresetBtn);

    topLayout->addStretch(1);

    m_importBtn = new QPushButton("Import JSON...", topBar);
    topLayout->addWidget(m_importBtn);

    m_exportBtn = new QPushButton("Export JSON...", topBar);
    topLayout->addWidget(m_exportBtn);

    mainLayout->addWidget(topBar);

    // 2. Middle Content: Tabs on Left, Live Preview on Right
    auto contentSplitter = new QHBoxLayout();
    contentSplitter->setSpacing(14);

    auto tabWidget = new QTabWidget(this);
    tabWidget->addTab(createUiTab(), "UI Appearance & Fonts");
    tabWidget->addTab(createTerminalTab(), "Terminal Windows & Fonts");
    tabWidget->addTab(createAnsiTab(), "16 ANSI Colors");
    contentSplitter->addWidget(tabWidget, 6);

    auto previewPanel = createPreviewPanel();
    contentSplitter->addWidget(previewPanel, 4);

    mainLayout->addLayout(contentSplitter, 1);

    // 3. Bottom Action Bar
    auto bottomBar = new QHBoxLayout();
    bottomBar->setSpacing(8);

    auto applyLiveBtn = new QPushButton("Apply Live", this);
    applyLiveBtn->setToolTip("Apply changes immediately to open windows and terminals without closing");
    connect(applyLiveBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onApplyLive);
    bottomBar->addWidget(applyLiveBtn);

    auto saveDefaultBtn = new QPushButton("Save as Default", this);
    saveDefaultBtn->setToolTip("Save this theme to ~/.config/niceterm/theme.json to persist across launches");
    connect(saveDefaultBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onSaveAsDefault);
    bottomBar->addWidget(saveDefaultBtn);

    bottomBar->addStretch(1);

    auto okBtn = new QPushButton("OK", this);
    okBtn->setDefault(true);
    okBtn->setStyleSheet("background-color: #2563eb; color: #ffffff; font-weight: bold; padding: 6px 18px; border-radius: 4px;");
    connect(okBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onOk);
    bottomBar->addWidget(okBtn);

    auto cancelBtn = new QPushButton("Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onCancel);
    bottomBar->addWidget(cancelBtn);

    mainLayout->addLayout(bottomBar);

    // Connections
    connect(m_presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ThemeSettingsDialog::onPresetChanged);
    connect(m_resetPresetBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onResetToPreset);
    connect(m_importBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onImportJson);
    connect(m_exportBtn, &QPushButton::clicked, this, &ThemeSettingsDialog::onExportJson);
}

void ThemeSettingsDialog::populatePresets() {
    m_presetCombo->clear();
    m_presetCombo->addItem("NiceTerm Dark (Default)", "niceterm-dark");
    m_presetCombo->addItem("Arc Dark", "arc-dark");
    m_presetCombo->addItem("Arc Light", "arc-light");
    m_presetCombo->addItem("Nord Dark", "nord-dark");
    m_presetCombo->addItem("Nord Light", "nord-light");
    m_presetCombo->addItem("Solarized Dark", "solarized-dark");
    m_presetCombo->addItem("Dracula", "dracula");
    m_presetCombo->addItem("Custom Theme...", "custom");
}

QWidget* ThemeSettingsDialog::createUiTab() {
    auto scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(12);

    // Typography Group
    auto fontGroup = new QGroupBox("UI Typography & Geometry", container);
    auto fontLayout = new QGridLayout(fontGroup);

    fontLayout->addWidget(new QLabel("Font Family:"), 0, 0);
    m_guiFontFamilyCombo = new QComboBox(fontGroup);
    m_guiFontFamilyCombo->setEditable(true);
    QFontDatabase db;
    QStringList fams = db.families();
    // Prioritize popular sans fonts
    QStringList preferred = {"Segoe UI", "Inter", "Roboto", "Ubuntu", "Cantarell", "Noto Sans", "Liberation Sans", "DejaVu Sans", "Arial"};
    for (const QString& pf : preferred) {
        if (fams.contains(pf)) m_guiFontFamilyCombo->addItem(pf);
    }
    m_guiFontFamilyCombo->insertSeparator(m_guiFontFamilyCombo->count());
    for (const QString& f : fams) {
        if (!preferred.contains(f)) m_guiFontFamilyCombo->addItem(f);
    }
    connect(m_guiFontFamilyCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        m_workingColors.fontFamily = val;
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontFamilyCombo, 0, 1, 1, 3);

    fontLayout->addWidget(new QLabel("Font Size:"), 1, 0);
    m_guiFontSizeSpin = new QSpinBox(fontGroup);
    m_guiFontSizeSpin->setRange(9, 24);
    m_guiFontSizeSpin->setSuffix(" px");
    connect(m_guiFontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        m_workingColors.fontSize = QString("%1px").arg(val);
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontSizeSpin, 1, 1);

    fontLayout->addWidget(new QLabel("Font Weight:"), 1, 2);
    m_guiFontWeightCombo = new QComboBox(fontGroup);
    m_guiFontWeightCombo->addItems({"normal", "medium", "demibold", "bold"});
    connect(m_guiFontWeightCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        m_workingColors.fontWeight = val;
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontWeightCombo, 1, 3);

    fontLayout->addWidget(new QLabel("Border Radius:"), 2, 0);
    m_borderRadiusSpin = new QSpinBox(fontGroup);
    m_borderRadiusSpin->setRange(0, 16);
    m_borderRadiusSpin->setSuffix(" px");
    connect(m_borderRadiusSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        m_workingColors.borderRadius = QString("%1px").arg(val);
        updatePreview();
    });
    fontLayout->addWidget(m_borderRadiusSpin, 2, 1);

    layout->addWidget(fontGroup);

    // Surfaces & Backgrounds Group
    auto surfGroup = new QGroupBox("Surfaces & Backgrounds", container);
    auto surfLayout = new QGridLayout(surfGroup);

    auto addColorRow = [this](QGridLayout* gl, int row, const QString& label, const QString& key, const QString& defaultHex) {
        gl->addWidget(new QLabel(label), row, 0);
        auto btn = new ColorButton(defaultHex);
        m_uiColorButtons[key] = btn;
        connect(btn, &ColorButton::colorChanged, this, [this, key](const QString& hex) {
            // Update key in m_workingColors via reflection helper
            if (key == "bgBase") m_workingColors.bgBase = hex;
            else if (key == "bgSurface") m_workingColors.bgSurface = hex;
            else if (key == "bgElevated") m_workingColors.bgElevated = hex;
            else if (key == "bgActive") m_workingColors.bgActive = hex;
            else if (key == "bgHeaderActive") m_workingColors.bgHeaderActive = hex;
            else if (key == "bgHeaderInactive") m_workingColors.bgHeaderInactive = hex;
            else if (key == "textPrimary") m_workingColors.textPrimary = hex;
            else if (key == "textSecondary") m_workingColors.textSecondary = hex;
            else if (key == "textMuted") m_workingColors.textMuted = hex;
            else if (key == "textDim") m_workingColors.textDim = hex;
            else if (key == "borderDefault") m_workingColors.borderDefault = hex;
            else if (key == "borderHeader") m_workingColors.borderHeader = hex;
            else if (key == "borderActive") m_workingColors.borderActive = hex;
            else if (key == "borderSubtle") m_workingColors.borderSubtle = hex;
            else if (key == "accentBlue") m_workingColors.accentBlue = hex;
            else if (key == "accentBlueDark") m_workingColors.accentBlueDark = hex;
            else if (key == "accentBlueHover") m_workingColors.accentBlueHover = hex;
            else if (key == "accentBlueLight") m_workingColors.accentBlueLight = hex;
            else if (key == "statusGreen") m_workingColors.statusGreen = hex;
            else if (key == "statusYellow") m_workingColors.statusYellow = hex;
            else if (key == "statusRed") m_workingColors.statusRed = hex;
            else if (key == "statusGray") m_workingColors.statusGray = hex;
            updatePreview();
        });
        gl->addWidget(btn, row, 1);
    };

    addColorRow(surfLayout, 0, "Base Window:", "bgBase", m_workingColors.bgBase);
    addColorRow(surfLayout, 1, "Surface (Panels):", "bgSurface", m_workingColors.bgSurface);
    addColorRow(surfLayout, 2, "Elevated (Dialogs):", "bgElevated", m_workingColors.bgElevated);
    addColorRow(surfLayout, 3, "Active View/Tab:", "bgActive", m_workingColors.bgActive);
    addColorRow(surfLayout, 4, "Active Header:", "bgHeaderActive", m_workingColors.bgHeaderActive);
    addColorRow(surfLayout, 5, "Inactive Header:", "bgHeaderInactive", m_workingColors.bgHeaderInactive);
    layout->addWidget(surfGroup);

    // Text & Accents Group
    auto textGroup = new QGroupBox("Typography & Accents", container);
    auto textLayout = new QGridLayout(textGroup);
    addColorRow(textLayout, 0, "Primary Text:", "textPrimary", m_workingColors.textPrimary);
    addColorRow(textLayout, 1, "Secondary Text:", "textSecondary", m_workingColors.textSecondary);
    addColorRow(textLayout, 2, "Muted Text:", "textMuted", m_workingColors.textMuted);
    addColorRow(textLayout, 3, "Accent Primary:", "accentBlue", m_workingColors.accentBlue);
    addColorRow(textLayout, 4, "Button Fill:", "accentBlueDark", m_workingColors.accentBlueDark);
    addColorRow(textLayout, 5, "Button Hover:", "accentBlueHover", m_workingColors.accentBlueHover);
    layout->addWidget(textGroup);

    // Borders & Status
    auto statusGroup = new QGroupBox("Borders & Status Indicators", container);
    auto statusLayout = new QGridLayout(statusGroup);
    addColorRow(statusLayout, 0, "Default Border:", "borderDefault", m_workingColors.borderDefault);
    addColorRow(statusLayout, 1, "Active/Focus Border:", "borderActive", m_workingColors.borderActive);
    addColorRow(statusLayout, 2, "Connected / Success:", "statusGreen", m_workingColors.statusGreen);
    addColorRow(statusLayout, 3, "Warning / Connecting:", "statusYellow", m_workingColors.statusYellow);
    addColorRow(statusLayout, 4, "Error / Disconnected:", "statusRed", m_workingColors.statusRed);
    addColorRow(statusLayout, 5, "Idle / Inactive:", "statusGray", m_workingColors.statusGray);
    layout->addWidget(statusGroup);

    layout->addStretch(1);
    scroll->setWidget(container);
    return scroll;
}

QWidget* ThemeSettingsDialog::createTerminalTab() {
    auto scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(12);

    // Terminal Font Group
    auto fontGroup = new QGroupBox("Terminal Font & Metrics", container);
    auto fontLayout = new QGridLayout(fontGroup);

    fontLayout->addWidget(new QLabel("Monospace Font:"), 0, 0);
    m_terminalFontFamilyCombo = new QComboBox(fontGroup);
    m_terminalFontFamilyCombo->setEditable(true);
    QFontDatabase db;
    QStringList fams = db.families();
    QStringList preferredMono = {"Monospace", "JetBrains Mono", "Fira Code", "Hack", "DejaVu Sans Mono", "Courier New", "Consolas", "Inconsolata"};
    for (const QString& pm : preferredMono) {
        if (fams.contains(pm)) m_terminalFontFamilyCombo->addItem(pm);
    }
    m_terminalFontFamilyCombo->insertSeparator(m_terminalFontFamilyCombo->count());
    for (const QString& f : fams) {
        if (db.isFixedPitch(f) && !preferredMono.contains(f)) {
            m_terminalFontFamilyCombo->addItem(f);
        }
    }
    connect(m_terminalFontFamilyCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        m_workingColors.terminalFontFamily = val;
        updatePreview();
    });
    fontLayout->addWidget(m_terminalFontFamilyCombo, 0, 1, 1, 3);

    fontLayout->addWidget(new QLabel("Font Size:"), 1, 0);
    m_terminalFontSizeSpin = new QSpinBox(fontGroup);
    m_terminalFontSizeSpin->setRange(8, 36);
    m_terminalFontSizeSpin->setSuffix(" pt");
    connect(m_terminalFontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        m_workingColors.terminalFontSize = val;
        updatePreview();
    });
    fontLayout->addWidget(m_terminalFontSizeSpin, 1, 1);

    fontLayout->addWidget(new QLabel("Line Spacing:"), 1, 2);
    m_terminalLineSpacingSpin = new QDoubleSpinBox(fontGroup);
    m_terminalLineSpacingSpin->setRange(0.80, 2.50);
    m_terminalLineSpacingSpin->setSingleStep(0.05);
    m_terminalLineSpacingSpin->setDecimals(2);
    m_terminalLineSpacingSpin->setSuffix(" x");
    connect(m_terminalLineSpacingSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double val) {
        m_workingColors.terminalLineSpacing = val;
        updatePreview();
    });
    fontLayout->addWidget(m_terminalLineSpacingSpin, 1, 3);

    layout->addWidget(fontGroup);

    // Terminal Colors Group
    auto colorGroup = new QGroupBox("Terminal Viewport & Text Colors", container);
    auto colorLayout = new QGridLayout(colorGroup);

    colorLayout->addWidget(new QLabel("Default Background:"), 0, 0);
    m_termBgBtn = new ColorButton(m_workingColors.terminalBgColor);
    connect(m_termBgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        m_workingColors.terminalBgColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termBgBtn, 0, 1);

    colorLayout->addWidget(new QLabel("Default Foreground:"), 1, 0);
    m_termFgBtn = new ColorButton(m_workingColors.terminalFgColor);
    connect(m_termFgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        m_workingColors.terminalFgColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termFgBtn, 1, 1);

    colorLayout->addWidget(new QLabel("Cursor Color:"), 2, 0);
    m_termCursorBtn = new ColorButton(m_workingColors.terminalCursorColor);
    connect(m_termCursorBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        m_workingColors.terminalCursorColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorBtn, 2, 1);

    colorLayout->addWidget(new QLabel("Cursor Shape:"), 3, 0);
    m_termCursorShapeCombo = new QComboBox(colorGroup);
    m_termCursorShapeCombo->addItems({"Block", "Bar", "Underline"});
    connect(m_termCursorShapeCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        m_workingColors.terminalCursorShape = val;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorShapeCombo, 3, 1);

    m_termCursorBlinkCheck = new QCheckBox("Cursor Blinking Enabled", colorGroup);
    connect(m_termCursorBlinkCheck, &QCheckBox::toggled, this, [this](bool val) {
        m_workingColors.terminalCursorBlink = val;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorBlinkCheck, 4, 0, 1, 2);

    colorLayout->addWidget(new QLabel("Selection Highlight:"), 5, 0);
    m_termSelectionBgBtn = new ColorButton(m_workingColors.terminalSelectionBg);
    connect(m_termSelectionBgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        m_workingColors.terminalSelectionBg = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termSelectionBgBtn, 5, 1);

    layout->addWidget(colorGroup);

    layout->addStretch(1);
    scroll->setWidget(container);
    return scroll;
}

QWidget* ThemeSettingsDialog::createAnsiTab() {
    auto scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(12);

    auto ansiGroup = new QGroupBox("Standard 16-Color ANSI Palette", container);
    auto grid = new QGridLayout(ansiGroup);
    grid->setSpacing(8);

    const QString names[16] = {
        "0: Black", "1: Red", "2: Green", "3: Yellow",
        "4: Blue", "5: Magenta", "6: Cyan", "7: White",
        "8: Bright Black", "9: Bright Red", "10: Bright Green", "11: Bright Yellow",
        "12: Bright Blue", "13: Bright Magenta", "14: Bright Cyan", "15: Bright White"
    };

    m_ansiButtons.resize(16);
    for (int i = 0; i < 16; ++i) {
        int r = (i < 8) ? i : (i - 8);
        int col = (i < 8) ? 0 : 2;

        grid->addWidget(new QLabel(names[i]), r, col);
        auto btn = new ColorButton("#ffffff");
        m_ansiButtons[i] = btn;
        connect(btn, &ColorButton::colorChanged, this, [this, i](const QString& hex) {
            switch (i) {
                case 0: m_workingColors.ansiBlack = hex; break;
                case 1: m_workingColors.ansiRed = hex; break;
                case 2: m_workingColors.ansiGreen = hex; break;
                case 3: m_workingColors.ansiYellow = hex; break;
                case 4: m_workingColors.ansiBlue = hex; break;
                case 5: m_workingColors.ansiMagenta = hex; break;
                case 6: m_workingColors.ansiCyan = hex; break;
                case 7: m_workingColors.ansiWhite = hex; break;
                case 8: m_workingColors.ansiBrightBlack = hex; break;
                case 9: m_workingColors.ansiBrightRed = hex; break;
                case 10: m_workingColors.ansiBrightGreen = hex; break;
                case 11: m_workingColors.ansiBrightYellow = hex; break;
                case 12: m_workingColors.ansiBrightBlue = hex; break;
                case 13: m_workingColors.ansiBrightMagenta = hex; break;
                case 14: m_workingColors.ansiBrightCyan = hex; break;
                case 15: m_workingColors.ansiBrightWhite = hex; break;
            }
            updatePreview();
        });
        grid->addWidget(btn, r, col + 1);
    }

    layout->addWidget(ansiGroup);
    layout->addStretch(1);
    scroll->setWidget(container);
    return scroll;
}

QWidget* ThemeSettingsDialog::createPreviewPanel() {
    auto panel = new QWidget(this);
    auto layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto prevTitle = new QLabel("Live Preview", panel);
    prevTitle->setStyleSheet("font-weight: bold; font-size: 13px; color: #a1a1aa;");
    layout->addWidget(prevTitle);

    // Mini UI Preview Box
    m_uiPreviewWidget = new QGroupBox("UI Preview", panel);
    auto uiPrevLayout = new QVBoxLayout(m_uiPreviewWidget);

    m_previewTabLabel = new QLabel("  SSH: production-server  x  ", m_uiPreviewWidget);
    uiPrevLayout->addWidget(m_previewTabLabel);

    auto btnRow = new QHBoxLayout();
    m_previewButton = new QPushButton("Action Button", m_uiPreviewWidget);
    btnRow->addWidget(m_previewButton);

    m_previewStatusDot = new QLabel(m_uiPreviewWidget);
    m_previewStatusDot->setFixedSize(10, 10);
    btnRow->addWidget(m_previewStatusDot);
    btnRow->addWidget(new QLabel("Connected", m_uiPreviewWidget));
    btnRow->addStretch(1);
    uiPrevLayout->addLayout(btnRow);

    layout->addWidget(m_uiPreviewWidget);

    // Mini Terminal Preview Box
    auto termGroup = new QGroupBox("Terminal Viewport Preview", panel);
    auto termLayout = new QVBoxLayout(termGroup);

    m_terminalPreviewLabel = new QLabel(termGroup);
    m_terminalPreviewLabel->setWordWrap(true);
    m_terminalPreviewLabel->setTextFormat(Qt::RichText);
    m_terminalPreviewLabel->setMinimumHeight(180);
    m_terminalPreviewLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    termLayout->addWidget(m_terminalPreviewLabel);

    layout->addWidget(termGroup);
    layout->addStretch(1);

    return panel;
}

void ThemeSettingsDialog::syncUiFromWorkingColors() {
    // UI Fonts
    if (m_guiFontFamilyCombo) {
        int idx = m_guiFontFamilyCombo->findText(m_workingColors.fontFamily);
        if (idx >= 0) m_guiFontFamilyCombo->setCurrentIndex(idx);
        else m_guiFontFamilyCombo->setEditText(m_workingColors.fontFamily);
    }
    if (m_guiFontSizeSpin) {
        QString s = m_workingColors.fontSize;
        s.remove("px");
        m_guiFontSizeSpin->setValue(s.toInt() > 0 ? s.toInt() : 12);
    }
    if (m_guiFontWeightCombo) {
        int idx = m_guiFontWeightCombo->findText(m_workingColors.fontWeight);
        if (idx >= 0) m_guiFontWeightCombo->setCurrentIndex(idx);
    }
    if (m_borderRadiusSpin) {
        QString s = m_workingColors.borderRadius;
        s.remove("px");
        m_borderRadiusSpin->setValue(s.toInt());
    }

    // UI Color buttons
    auto setBtn = [this](const QString& key, const QString& hex) {
        if (m_uiColorButtons.contains(key)) {
            m_uiColorButtons[key]->setColorHex(hex);
        }
    };
    setBtn("bgBase", m_workingColors.bgBase);
    setBtn("bgSurface", m_workingColors.bgSurface);
    setBtn("bgElevated", m_workingColors.bgElevated);
    setBtn("bgActive", m_workingColors.bgActive);
    setBtn("bgHeaderActive", m_workingColors.bgHeaderActive);
    setBtn("bgHeaderInactive", m_workingColors.bgHeaderInactive);
    setBtn("textPrimary", m_workingColors.textPrimary);
    setBtn("textSecondary", m_workingColors.textSecondary);
    setBtn("textMuted", m_workingColors.textMuted);
    setBtn("textDim", m_workingColors.textDim);
    setBtn("borderDefault", m_workingColors.borderDefault);
    setBtn("borderHeader", m_workingColors.borderHeader);
    setBtn("borderActive", m_workingColors.borderActive);
    setBtn("borderSubtle", m_workingColors.borderSubtle);
    setBtn("accentBlue", m_workingColors.accentBlue);
    setBtn("accentBlueDark", m_workingColors.accentBlueDark);
    setBtn("accentBlueHover", m_workingColors.accentBlueHover);
    setBtn("accentBlueLight", m_workingColors.accentBlueLight);
    setBtn("statusGreen", m_workingColors.statusGreen);
    setBtn("statusYellow", m_workingColors.statusYellow);
    setBtn("statusRed", m_workingColors.statusRed);
    setBtn("statusGray", m_workingColors.statusGray);

    // Terminal settings
    if (m_terminalFontFamilyCombo) {
        int idx = m_terminalFontFamilyCombo->findText(m_workingColors.terminalFontFamily);
        if (idx >= 0) m_terminalFontFamilyCombo->setCurrentIndex(idx);
        else m_terminalFontFamilyCombo->setEditText(m_workingColors.terminalFontFamily);
    }
    if (m_terminalFontSizeSpin) {
        m_terminalFontSizeSpin->setValue(m_workingColors.terminalFontSize > 0 ? m_workingColors.terminalFontSize : 11);
    }
    if (m_terminalLineSpacingSpin) {
        m_terminalLineSpacingSpin->setValue(m_workingColors.terminalLineSpacing >= 0.5 ? m_workingColors.terminalLineSpacing : 1.0);
    }
    if (m_termBgBtn) m_termBgBtn->setColorHex(m_workingColors.terminalBgColor);
    if (m_termFgBtn) m_termFgBtn->setColorHex(m_workingColors.terminalFgColor);
    if (m_termCursorBtn) m_termCursorBtn->setColorHex(m_workingColors.terminalCursorColor);
    if (m_termCursorShapeCombo) {
        int idx = m_termCursorShapeCombo->findText(m_workingColors.terminalCursorShape);
        if (idx >= 0) m_termCursorShapeCombo->setCurrentIndex(idx);
    }
    if (m_termCursorBlinkCheck) {
        m_termCursorBlinkCheck->setChecked(m_workingColors.terminalCursorBlink);
    }
    if (m_termSelectionBgBtn) m_termSelectionBgBtn->setColorHex(m_workingColors.terminalSelectionBg);

    // ANSI buttons
    if (m_ansiButtons.size() >= 16) {
        m_ansiButtons[0]->setColorHex(m_workingColors.ansiBlack);
        m_ansiButtons[1]->setColorHex(m_workingColors.ansiRed);
        m_ansiButtons[2]->setColorHex(m_workingColors.ansiGreen);
        m_ansiButtons[3]->setColorHex(m_workingColors.ansiYellow);
        m_ansiButtons[4]->setColorHex(m_workingColors.ansiBlue);
        m_ansiButtons[5]->setColorHex(m_workingColors.ansiMagenta);
        m_ansiButtons[6]->setColorHex(m_workingColors.ansiCyan);
        m_ansiButtons[7]->setColorHex(m_workingColors.ansiWhite);
        m_ansiButtons[8]->setColorHex(m_workingColors.ansiBrightBlack);
        m_ansiButtons[9]->setColorHex(m_workingColors.ansiBrightRed);
        m_ansiButtons[10]->setColorHex(m_workingColors.ansiBrightGreen);
        m_ansiButtons[11]->setColorHex(m_workingColors.ansiBrightYellow);
        m_ansiButtons[12]->setColorHex(m_workingColors.ansiBrightBlue);
        m_ansiButtons[13]->setColorHex(m_workingColors.ansiBrightMagenta);
        m_ansiButtons[14]->setColorHex(m_workingColors.ansiBrightCyan);
        m_ansiButtons[15]->setColorHex(m_workingColors.ansiBrightWhite);
    }
}

void ThemeSettingsDialog::updatePreview() {
    // 1. Update UI Preview
    if (m_uiPreviewWidget) {
        m_uiPreviewWidget->setStyleSheet(QString(
            "QGroupBox {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3;"
            "  color: %4;"
            "  padding: 10px;"
            "}"
        ).arg(m_workingColors.bgSurface, m_workingColors.borderDefault, m_workingColors.borderRadius, m_workingColors.textPrimary));
    }

    if (m_previewTabLabel) {
        m_previewTabLabel->setStyleSheet(QString(
            "background-color: %1; color: %2; border: 1px solid %3; border-radius: %4; padding: 4px 8px; font-weight: bold;"
        ).arg(m_workingColors.bgActive, m_workingColors.textPrimary, m_workingColors.borderActive, m_workingColors.borderRadius));
    }

    if (m_previewButton) {
        m_previewButton->setStyleSheet(QString(
            "background-color: %1; color: #ffffff; border: none; border-radius: %2; padding: 6px 12px; font-weight: bold;"
        ).arg(m_workingColors.accentBlueDark, m_workingColors.borderRadius));
    }

    if (m_previewStatusDot) {
        m_previewStatusDot->setStyleSheet(QString(
            "background-color: %1; border-radius: 5px;"
        ).arg(m_workingColors.statusGreen));
    }

    // 2. Update Terminal Preview Rich Text
    if (m_terminalPreviewLabel) {
        QString termBg = m_workingColors.terminalBgColor;
        QString termFg = m_workingColors.terminalFgColor;
        QString termFont = m_workingColors.terminalFontFamily;
        if (termFont.isEmpty()) termFont = "monospace";
        int termSize = m_workingColors.terminalFontSize > 0 ? m_workingColors.terminalFontSize : 11;
        double lineSpacing = m_workingColors.terminalLineSpacing >= 0.5 ? m_workingColors.terminalLineSpacing : 1.0;

        QString cBlue = m_workingColors.ansiBlue;
        QString cGreen = m_workingColors.ansiGreen;
        QString cRed = m_workingColors.ansiRed;
        QString cYellow = m_workingColors.ansiYellow;
        QString cCursor = m_workingColors.terminalCursorColor;
        QString cSel = m_workingColors.terminalSelectionBg;

        QString html = QString(
            "<div style=\"background-color: %1; color: %2; font-family: '%3', monospace; font-size: %4pt; line-height: %5; padding: 8px; border-radius: 4px;\">"
            "<span style=\"color: %6; font-weight: bold;\">user@niceterm</span>:<span style=\"color: %7;\">~/workspace</span>$ ls -la<br/>"
            "<span style=\"color: %8;\">drwxr-xr-x</span>  4 user user 4096 Nov 17 <span style=\"color: %7; font-weight: bold;\">buildkit</span><br/>"
            "<span style=\"color: %8;\">-rw-r--r--</span>  1 user user 1824 Nov 17 <span style=\"background-color: %9; color: #ffffff;\">CMakeLists.txt</span><br/>"
            "<span style=\"color: %8;\">-rwxr-xr-x</span>  1 user user 8940 Nov 17 <span style=\"color: %6; font-weight: bold;\">run_tests.sh</span><br/>"
            "<span style=\"color: %10;\">[WARNING]</span> 0 errors detected<br/>"
            "<span style=\"color: %6; font-weight: bold;\">user@niceterm</span>:<span style=\"color: %7;\">~/workspace</span>$ git status<span style=\"background-color: %11; color: %1;\">&nbsp;</span>"
            "</div>"
        ).arg(termBg, termFg, termFont)
         .arg(termSize).arg(lineSpacing)
         .arg(cGreen, cBlue, m_workingColors.ansiBrightBlack, cSel, cYellow, cCursor);

        m_terminalPreviewLabel->setText(html);
    }
}

void ThemeSettingsDialog::onPresetChanged(int index) {
    QString presetCode = m_presetCombo->itemData(index).toString();
    if (presetCode == "custom") return;

    ThemePreset preset = Theme::presetFromString(presetCode);
    m_workingColors = Theme::getPresetColors(preset);
    syncUiFromWorkingColors();
    updatePreview();
}

void ThemeSettingsDialog::onResetToPreset() {
    onPresetChanged(m_presetCombo->currentIndex());
}

void ThemeSettingsDialog::onImportJson() {
    QString path = QFileDialog::getOpenFileName(this, "Import Theme JSON", QString(), "JSON Files (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;

    // Load into temporary theme and pull out colors
    Theme::resetToDefault();
    Theme::loadFromJson(doc.object());
    m_workingColors = Theme::colors();

    // Set combo to custom
    int customIdx = m_presetCombo->findData("custom");
    if (customIdx >= 0) m_presetCombo->setCurrentIndex(customIdx);

    syncUiFromWorkingColors();
    updatePreview();
}

void ThemeSettingsDialog::onExportJson() {
    QString path = QFileDialog::getSaveFileName(this, "Export Theme JSON", "theme-custom.json", "JSON Files (*.json)");
    if (path.isEmpty()) return;

    // Temporarily apply working colors to Theme to serialize
    Theme::loadFromJson(QJsonDocument::fromJson(QJsonDocument(Theme::toJson()).toJson()).object());
    // Directly apply working colors
    Theme::resetToDefault();
    // Build JSON from m_workingColors
    QJsonObject json;
    json["bgBase"] = m_workingColors.bgBase;
    json["bgSurface"] = m_workingColors.bgSurface;
    json["bgElevated"] = m_workingColors.bgElevated;
    json["bgActive"] = m_workingColors.bgActive;
    json["bgHeaderActive"] = m_workingColors.bgHeaderActive;
    json["bgHeaderInactive"] = m_workingColors.bgHeaderInactive;
    json["textPrimary"] = m_workingColors.textPrimary;
    json["textSecondary"] = m_workingColors.textSecondary;
    json["textMuted"] = m_workingColors.textMuted;
    json["textDim"] = m_workingColors.textDim;
    json["borderDefault"] = m_workingColors.borderDefault;
    json["borderHeader"] = m_workingColors.borderHeader;
    json["borderActive"] = m_workingColors.borderActive;
    json["borderFocus"] = m_workingColors.borderFocus;
    json["borderSubtle"] = m_workingColors.borderSubtle;
    json["accentBlue"] = m_workingColors.accentBlue;
    json["accentBlueDark"] = m_workingColors.accentBlueDark;
    json["accentBlueHover"] = m_workingColors.accentBlueHover;
    json["accentBlueLight"] = m_workingColors.accentBlueLight;
    json["statusGreen"] = m_workingColors.statusGreen;
    json["statusYellow"] = m_workingColors.statusYellow;
    json["statusRed"] = m_workingColors.statusRed;
    json["statusGray"] = m_workingColors.statusGray;
    json["badgeTotpBg"] = m_workingColors.badgeTotpBg;
    json["badgeTotpBorder"] = m_workingColors.badgeTotpBorder;
    json["badgeTotpText"] = m_workingColors.badgeTotpText;
    json["fontFamily"] = m_workingColors.fontFamily;
    json["fontSize"] = m_workingColors.fontSize;
    json["fontWeight"] = m_workingColors.fontWeight;
    json["terminalFontFamily"] = m_workingColors.terminalFontFamily;
    json["terminalFontSize"] = m_workingColors.terminalFontSize;
    json["terminalFontWeight"] = m_workingColors.terminalFontWeight;
    json["terminalLineSpacing"] = m_workingColors.terminalLineSpacing;
    json["borderRadius"] = m_workingColors.borderRadius;
    json["iconTheme"] = m_workingColors.iconTheme;
    json["iconColor"] = m_workingColors.iconColor;
    json["iconColorMuted"] = m_workingColors.iconColorMuted;
    json["iconColorAccent"] = m_workingColors.iconColorAccent;
    json["terminalBgColor"] = m_workingColors.terminalBgColor;
    json["terminalFgColor"] = m_workingColors.terminalFgColor;
    json["terminalCursorColor"] = m_workingColors.terminalCursorColor;
    json["terminalCursorShape"] = m_workingColors.terminalCursorShape;
    json["terminalCursorBlink"] = m_workingColors.terminalCursorBlink;
    json["terminalSelectionBg"] = m_workingColors.terminalSelectionBg;
    json["terminalSelectionFg"] = m_workingColors.terminalSelectionFg;
    json["ansiBlack"] = m_workingColors.ansiBlack;
    json["ansiRed"] = m_workingColors.ansiRed;
    json["ansiGreen"] = m_workingColors.ansiGreen;
    json["ansiYellow"] = m_workingColors.ansiYellow;
    json["ansiBlue"] = m_workingColors.ansiBlue;
    json["ansiMagenta"] = m_workingColors.ansiMagenta;
    json["ansiCyan"] = m_workingColors.ansiCyan;
    json["ansiWhite"] = m_workingColors.ansiWhite;
    json["ansiBrightBlack"] = m_workingColors.ansiBrightBlack;
    json["ansiBrightRed"] = m_workingColors.ansiBrightRed;
    json["ansiBrightGreen"] = m_workingColors.ansiBrightGreen;
    json["ansiBrightYellow"] = m_workingColors.ansiBrightYellow;
    json["ansiBrightBlue"] = m_workingColors.ansiBrightBlue;
    json["ansiBrightMagenta"] = m_workingColors.ansiBrightMagenta;
    json["ansiBrightCyan"] = m_workingColors.ansiBrightCyan;
    json["ansiBrightWhite"] = m_workingColors.ansiBrightWhite;

    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        file.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
        file.close();
    }
}

void ThemeSettingsDialog::onApplyLive() {
    // Export working colors to JSON and reload into Theme
    QJsonObject json;
    json["bgBase"] = m_workingColors.bgBase;
    json["bgSurface"] = m_workingColors.bgSurface;
    json["bgElevated"] = m_workingColors.bgElevated;
    json["bgActive"] = m_workingColors.bgActive;
    json["bgHeaderActive"] = m_workingColors.bgHeaderActive;
    json["bgHeaderInactive"] = m_workingColors.bgHeaderInactive;
    json["textPrimary"] = m_workingColors.textPrimary;
    json["textSecondary"] = m_workingColors.textSecondary;
    json["textMuted"] = m_workingColors.textMuted;
    json["textDim"] = m_workingColors.textDim;
    json["borderDefault"] = m_workingColors.borderDefault;
    json["borderHeader"] = m_workingColors.borderHeader;
    json["borderActive"] = m_workingColors.borderActive;
    json["borderFocus"] = m_workingColors.borderFocus;
    json["borderSubtle"] = m_workingColors.borderSubtle;
    json["accentBlue"] = m_workingColors.accentBlue;
    json["accentBlueDark"] = m_workingColors.accentBlueDark;
    json["accentBlueHover"] = m_workingColors.accentBlueHover;
    json["accentBlueLight"] = m_workingColors.accentBlueLight;
    json["statusGreen"] = m_workingColors.statusGreen;
    json["statusYellow"] = m_workingColors.statusYellow;
    json["statusRed"] = m_workingColors.statusRed;
    json["statusGray"] = m_workingColors.statusGray;
    json["badgeTotpBg"] = m_workingColors.badgeTotpBg;
    json["badgeTotpBorder"] = m_workingColors.badgeTotpBorder;
    json["badgeTotpText"] = m_workingColors.badgeTotpText;
    json["fontFamily"] = m_workingColors.fontFamily;
    json["fontSize"] = m_workingColors.fontSize;
    json["fontWeight"] = m_workingColors.fontWeight;
    json["terminalFontFamily"] = m_workingColors.terminalFontFamily;
    json["terminalFontSize"] = m_workingColors.terminalFontSize;
    json["terminalFontWeight"] = m_workingColors.terminalFontWeight;
    json["terminalLineSpacing"] = m_workingColors.terminalLineSpacing;
    json["borderRadius"] = m_workingColors.borderRadius;
    json["iconTheme"] = m_workingColors.iconTheme;
    json["iconColor"] = m_workingColors.iconColor;
    json["iconColorMuted"] = m_workingColors.iconColorMuted;
    json["iconColorAccent"] = m_workingColors.iconColorAccent;
    json["terminalBgColor"] = m_workingColors.terminalBgColor;
    json["terminalFgColor"] = m_workingColors.terminalFgColor;
    json["terminalCursorColor"] = m_workingColors.terminalCursorColor;
    json["terminalCursorShape"] = m_workingColors.terminalCursorShape;
    json["terminalCursorBlink"] = m_workingColors.terminalCursorBlink;
    json["terminalSelectionBg"] = m_workingColors.terminalSelectionBg;
    json["terminalSelectionFg"] = m_workingColors.terminalSelectionFg;
    json["ansiBlack"] = m_workingColors.ansiBlack;
    json["ansiRed"] = m_workingColors.ansiRed;
    json["ansiGreen"] = m_workingColors.ansiGreen;
    json["ansiYellow"] = m_workingColors.ansiYellow;
    json["ansiBlue"] = m_workingColors.ansiBlue;
    json["ansiMagenta"] = m_workingColors.ansiMagenta;
    json["ansiCyan"] = m_workingColors.ansiCyan;
    json["ansiWhite"] = m_workingColors.ansiWhite;
    json["ansiBrightBlack"] = m_workingColors.ansiBrightBlack;
    json["ansiBrightRed"] = m_workingColors.ansiBrightRed;
    json["ansiBrightGreen"] = m_workingColors.ansiBrightGreen;
    json["ansiBrightYellow"] = m_workingColors.ansiBrightYellow;
    json["ansiBrightBlue"] = m_workingColors.ansiBrightBlue;
    json["ansiBrightMagenta"] = m_workingColors.ansiBrightMagenta;
    json["ansiBrightCyan"] = m_workingColors.ansiBrightCyan;
    json["ansiBrightWhite"] = m_workingColors.ansiBrightWhite;

    Theme::loadFromJson(json);
    emit themeApplied();
}

void ThemeSettingsDialog::onSaveAsDefault() {
    onApplyLive();
    Theme::saveTheme(Theme::defaultThemePath());
}

void ThemeSettingsDialog::onOk() {
    onSaveAsDefault();
    accept();
}

void ThemeSettingsDialog::onCancel() {
    // Revert to original colors before opening
    Theme::resetToDefault();
    QJsonObject origJson;
    origJson["bgBase"] = m_originalColors.bgBase;
    origJson["bgSurface"] = m_originalColors.bgSurface;
    origJson["bgElevated"] = m_originalColors.bgElevated;
    origJson["bgActive"] = m_originalColors.bgActive;
    origJson["bgHeaderActive"] = m_originalColors.bgHeaderActive;
    origJson["bgHeaderInactive"] = m_originalColors.bgHeaderInactive;
    origJson["textPrimary"] = m_originalColors.textPrimary;
    origJson["textSecondary"] = m_originalColors.textSecondary;
    origJson["textMuted"] = m_originalColors.textMuted;
    origJson["textDim"] = m_originalColors.textDim;
    origJson["borderDefault"] = m_originalColors.borderDefault;
    origJson["borderHeader"] = m_originalColors.borderHeader;
    origJson["borderActive"] = m_originalColors.borderActive;
    origJson["borderFocus"] = m_originalColors.borderFocus;
    origJson["borderSubtle"] = m_originalColors.borderSubtle;
    origJson["accentBlue"] = m_originalColors.accentBlue;
    origJson["accentBlueDark"] = m_originalColors.accentBlueDark;
    origJson["accentBlueHover"] = m_originalColors.accentBlueHover;
    origJson["accentBlueLight"] = m_originalColors.accentBlueLight;
    origJson["statusGreen"] = m_originalColors.statusGreen;
    origJson["statusYellow"] = m_originalColors.statusYellow;
    origJson["statusRed"] = m_originalColors.statusRed;
    origJson["statusGray"] = m_originalColors.statusGray;
    origJson["badgeTotpBg"] = m_originalColors.badgeTotpBg;
    origJson["badgeTotpBorder"] = m_originalColors.badgeTotpBorder;
    origJson["badgeTotpText"] = m_originalColors.badgeTotpText;
    origJson["fontFamily"] = m_originalColors.fontFamily;
    origJson["fontSize"] = m_originalColors.fontSize;
    origJson["fontWeight"] = m_originalColors.fontWeight;
    origJson["terminalFontFamily"] = m_originalColors.terminalFontFamily;
    origJson["terminalFontSize"] = m_originalColors.terminalFontSize;
    origJson["terminalFontWeight"] = m_originalColors.terminalFontWeight;
    origJson["terminalLineSpacing"] = m_originalColors.terminalLineSpacing;
    origJson["borderRadius"] = m_originalColors.borderRadius;
    origJson["iconTheme"] = m_originalColors.iconTheme;
    origJson["iconColor"] = m_originalColors.iconColor;
    origJson["iconColorMuted"] = m_originalColors.iconColorMuted;
    origJson["iconColorAccent"] = m_originalColors.iconColorAccent;
    origJson["terminalBgColor"] = m_originalColors.terminalBgColor;
    origJson["terminalFgColor"] = m_originalColors.terminalFgColor;
    origJson["terminalCursorColor"] = m_originalColors.terminalCursorColor;
    origJson["terminalCursorShape"] = m_originalColors.terminalCursorShape;
    origJson["terminalCursorBlink"] = m_originalColors.terminalCursorBlink;
    origJson["terminalSelectionBg"] = m_originalColors.terminalSelectionBg;
    origJson["terminalSelectionFg"] = m_originalColors.terminalSelectionFg;
    origJson["ansiBlack"] = m_originalColors.ansiBlack;
    origJson["ansiRed"] = m_originalColors.ansiRed;
    origJson["ansiGreen"] = m_originalColors.ansiGreen;
    origJson["ansiYellow"] = m_originalColors.ansiYellow;
    origJson["ansiBlue"] = m_originalColors.ansiBlue;
    origJson["ansiMagenta"] = m_originalColors.ansiMagenta;
    origJson["ansiCyan"] = m_originalColors.ansiCyan;
    origJson["ansiWhite"] = m_originalColors.ansiWhite;
    origJson["ansiBrightBlack"] = m_originalColors.ansiBrightBlack;
    origJson["ansiBrightRed"] = m_originalColors.ansiBrightRed;
    origJson["ansiBrightGreen"] = m_originalColors.ansiBrightGreen;
    origJson["ansiBrightYellow"] = m_originalColors.ansiBrightYellow;
    origJson["ansiBrightBlue"] = m_originalColors.ansiBrightBlue;
    origJson["ansiBrightMagenta"] = m_originalColors.ansiBrightMagenta;
    origJson["ansiBrightCyan"] = m_originalColors.ansiBrightCyan;
    origJson["ansiBrightWhite"] = m_originalColors.ansiBrightWhite;

    Theme::loadFromJson(origJson);
    emit themeApplied();
    reject();
}

} // namespace NiceTerm
