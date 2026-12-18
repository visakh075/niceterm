#include "PreferencesDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QColorDialog>
#include <QFileDialog>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>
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
    const auto& tc = Theme::colors();
    setStyleSheet(QString(
        "QPushButton {"
        "  text-align: left;"
        "  padding: 4px 8px;"
        "  border: 1px solid %1;"
        "  border-radius: %2;"
        "  background-color: %3;"
        "  color: %4;"
        "  font-family: monospace;"
        "  font-size: 11px;"
        "}"
        "QPushButton:hover {"
        "  border-color: %5;"
        "  background-color: %6;"
        "}"
    ).arg(tc.borderSubtle,
          tc.borderRadius.isEmpty() ? QString("4px") : tc.borderRadius,
          tc.bgElevated,
          tc.textSecondary,
          tc.borderActive,
          tc.bgSurface));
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
// PreferencesDialog Implementation
// ============================================================================

PreferencesDialog::PreferencesDialog(QWidget* parent, PreferencesTab initialTab)
    : QDialog(parent)
{
    setWindowTitle("Preferences");
    setWindowIcon(IconHelper::settingsIcon());
    setSizeGripEnabled(true);
    setMinimumSize(640, 480);
    resize(960, 740);

    // Snapshot existing configurations for editing and rollback
    m_originalThemeColors = Theme::colors();
    m_workingThemeColors = m_originalThemeColors;

    auto& appCfg = AppConfig::instance();
    m_workingLogging = appCfg.logging;
    m_workingSessionConfigPath = appCfg.sessionConfigPath;
    m_workingSshMode = appCfg.sshBinaryMode;
    m_workingCustomSshPath = appCfg.customSshPath;

    // Harmonize fonts between AppConfig and Theme
    if (!m_workingThemeColors.terminalFontFamily.isEmpty()) {
        appCfg.font.terminalFontFamily = m_workingThemeColors.terminalFontFamily;
    }
    if (m_workingThemeColors.terminalFontSize > 0) {
        appCfg.font.terminalFontSize = m_workingThemeColors.terminalFontSize;
    }

    setupUi();
    syncUiFromWorkingConfig();
    updatePreview();
    setCurrentTab(initialTab);
}

void PreferencesDialog::setCurrentTab(PreferencesTab tab) {
    if (m_tabWidget) {
        m_tabWidget->setCurrentIndex(static_cast<int>(tab));
    }
}

void PreferencesDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(12);

    // 1. Header with Title & Subtitle
    auto headerBox = new QWidget(this);
    auto headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(10);

    auto iconLabel = new QLabel(headerBox);
    iconLabel->setPixmap(IconHelper::settingsIcon().pixmap(28, 28));
    headerLayout->addWidget(iconLabel);

    auto titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);
    auto titleLabel = new QLabel("Preferences", headerBox);
    titleLabel->setStyleSheet("font-size: 16px; font-weight: bold; color: #ffffff;");
    auto subLabel = new QLabel("Consolidated settings for application storage, appearance, terminal, and session logging.", headerBox);
    subLabel->setStyleSheet("font-size: 11px; color: #a1a1aa;");
    titleCol->addWidget(titleLabel);
    titleCol->addWidget(subLabel);
    headerLayout->addLayout(titleCol);
    headerLayout->addStretch(1);

    mainLayout->addWidget(headerBox);

    // 2. Tab Widget (previews live inside Appearance & Terminal tabs)
    m_tabWidget = new QTabWidget(this);
    m_tabWidget->addTab(createGeneralTab(), IconHelper::folderIcon(), "General");
    m_tabWidget->addTab(createAppearanceTab(), IconHelper::layoutIcon(), "Appearance");
    m_tabWidget->addTab(createTerminalTab(), IconHelper::sshIcon(), "Terminal");
    m_tabWidget->addTab(createLoggingTab(), IconHelper::logIcon(), "Logging");

    mainLayout->addWidget(m_tabWidget, 1);

    // 3. Bottom Action Bar
    auto bottomBar = new QHBoxLayout();
    bottomBar->setSpacing(8);

    auto applyLiveBtn = new QPushButton(IconHelper::refreshIcon(), "Apply Live", this);
    applyLiveBtn->setToolTip("Apply changes immediately to running application and open terminals without closing");
    connect(applyLiveBtn, &QPushButton::clicked, this, &PreferencesDialog::onApplyLive);
    bottomBar->addWidget(applyLiveBtn);

    auto saveDefaultBtn = new QPushButton(IconHelper::checkIcon(), "Save as Default", this);
    saveDefaultBtn->setToolTip("Save as default configuration to persist across future application launches");
    connect(saveDefaultBtn, &QPushButton::clicked, this, &PreferencesDialog::onSaveAsDefault);
    bottomBar->addWidget(saveDefaultBtn);

    bottomBar->addStretch(1);

    auto okBtn = new QPushButton(IconHelper::checkIcon(QColor("#ffffff")), "OK", this);
    okBtn->setObjectName("primaryButton");
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, &PreferencesDialog::onOk);
    bottomBar->addWidget(okBtn);

    auto cancelBtn = new QPushButton(IconHelper::closeIcon(), "Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, &PreferencesDialog::onCancel);
    bottomBar->addWidget(cancelBtn);

    mainLayout->addLayout(bottomBar);
}

// ============================================================================
// Tab 1: General (Sessions & SSH)
// ============================================================================

QWidget* PreferencesDialog::createGeneralTab() {
    auto scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(14);

    const auto& c = Theme::colors();
    QString helpStyle = QString("color: %1; font-size: 11px;").arg(c.textMuted);

    // Session Storage Group
    auto sessionGroup = new QGroupBox("Session Storage Location", container);
    auto sessLayout = new QVBoxLayout(sessionGroup);
    sessLayout->setSpacing(8);

    sessLayout->addWidget(new QLabel("Session File Path (sessions.json):", sessionGroup));
    auto sessRow = new QHBoxLayout();
    m_sessionsFileEdit = new QLineEdit(sessionGroup);
    sessRow->addWidget(m_sessionsFileEdit, 1);

    m_browseSessionsBtn = new QToolButton(sessionGroup);
    m_browseSessionsBtn->setText("Browse...");
    connect(m_browseSessionsBtn, &QToolButton::clicked, this, &PreferencesDialog::onBrowseSessionsFile);
    sessRow->addWidget(m_browseSessionsBtn);
    sessLayout->addLayout(sessRow);

    auto sessHelp = new QLabel("Default storage file for all saved SSH, Serial, Local, and Telnet sessions.", sessionGroup);
    sessHelp->setStyleSheet(helpStyle);
    sessLayout->addWidget(sessHelp);
    layout->addWidget(sessionGroup);

    // SSH Client Executable Group
    auto sshGroup = new QGroupBox("SSH && SFTP Client Executable", container);
    auto sshLayout = new QVBoxLayout(sshGroup);
    sshLayout->setSpacing(8);

    auto sshModeRow = new QHBoxLayout();
    sshModeRow->addWidget(new QLabel("SSH Binary Selection:"));
    m_sshModeCombo = new QComboBox(sshGroup);
    m_sshModeCombo->addItem("System OpenSSH (Default - 1st Priority)", "System");
    m_sshModeCombo->addItem("Bundled SSH", "Bundled");
    m_sshModeCombo->addItem("Custom Path...", "Custom");
    connect(m_sshModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PreferencesDialog::onSshModeChanged);
    sshModeRow->addWidget(m_sshModeCombo, 1);
    sshLayout->addLayout(sshModeRow);

    auto customRow = new QHBoxLayout();
    m_customSshEdit = new QLineEdit(sshGroup);
    m_customSshEdit->setPlaceholderText("Enter custom path to ssh binary (e.g. /usr/local/bin/ssh)");
    customRow->addWidget(m_customSshEdit, 1);

    m_browseSshBtn = new QToolButton(sshGroup);
    m_browseSshBtn->setText("Browse...");
    connect(m_browseSshBtn, &QToolButton::clicked, this, &PreferencesDialog::onBrowseSshBinary);
    customRow->addWidget(m_browseSshBtn);
    sshLayout->addLayout(customRow);

    QString sysSsh = AppConfig::detectSystemSsh();
    m_sshStatusLabel = new QLabel(sshGroup);
    m_sshStatusLabel->setText(sysSsh.isEmpty() ? "System SSH: Not detected in standard PATH" : QString("Detected System SSH: %1").arg(sysSsh));
    m_sshStatusLabel->setStyleSheet(helpStyle);
    sshLayout->addWidget(m_sshStatusLabel);

    QString sysSftp = AppConfig::detectSystemSftp();
    m_sftpStatusLabel = new QLabel(sshGroup);
    m_sftpStatusLabel->setText(sysSftp.isEmpty() ? "System SFTP: Not detected in standard PATH" : QString("Detected System SFTP: %1").arg(sysSftp));
    m_sftpStatusLabel->setStyleSheet(helpStyle);
    sshLayout->addWidget(m_sftpStatusLabel);

    layout->addWidget(sshGroup);
    layout->addStretch(1);

    scroll->setWidget(container);
    return scroll;
}

// ============================================================================
// Tab 2: Appearance & Theme
// ============================================================================

QWidget* PreferencesDialog::createAppearanceTab() {
    auto tabWidget = new QWidget();
    auto tabLayout = new QVBoxLayout(tabWidget);
    tabLayout->setContentsMargins(8, 8, 8, 8);
    tabLayout->setSpacing(10);

    // Top Preset Bar inside Appearance Tab
    auto presetBar = new QHBoxLayout();
    presetBar->addWidget(new QLabel("Theme Preset:", tabWidget));
    m_presetCombo = new QComboBox(tabWidget);
    m_presetCombo->setMinimumWidth(180);
    populatePresets();
    connect(m_presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PreferencesDialog::onPresetChanged);
    presetBar->addWidget(m_presetCombo);

    m_resetPresetBtn = new QPushButton(IconHelper::refreshIcon(), "Reset to Preset", tabWidget);
    connect(m_resetPresetBtn, &QPushButton::clicked, this, &PreferencesDialog::onResetToPreset);
    presetBar->addWidget(m_resetPresetBtn);
    presetBar->addStretch(1);

    m_importThemeBtn = new QPushButton(IconHelper::folderOpenIcon(), "Import JSON...", tabWidget);
    connect(m_importThemeBtn, &QPushButton::clicked, this, &PreferencesDialog::onImportThemeJson);
    presetBar->addWidget(m_importThemeBtn);

    m_exportThemeBtn = new QPushButton(IconHelper::uploadIcon(), "Export JSON...", tabWidget);
    connect(m_exportThemeBtn, &QPushButton::clicked, this, &PreferencesDialog::onExportThemeJson);
    presetBar->addWidget(m_exportThemeBtn);
    tabLayout->addLayout(presetBar);

    tabLayout->addWidget(createUiPreviewGroup(tabWidget));

    auto scroll = new QScrollArea(tabWidget);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(12);

    // Typography Group
    auto fontGroup = new QGroupBox("UI Typography && Geometry", container);
    auto fontLayout = new QGridLayout(fontGroup);

    fontLayout->addWidget(new QLabel("GUI Font Family:"), 0, 0);
    m_guiFontFamilyCombo = new QComboBox(fontGroup);
    m_guiFontFamilyCombo->setEditable(true);
    QFontDatabase db;
    QStringList fams = db.families();
    QStringList preferred = {"Segoe UI", "Inter", "Roboto", "Ubuntu", "Cantarell", "Noto Sans", "Liberation Sans", "DejaVu Sans", "Arial"};
    for (const QString& pf : preferred) {
        if (fams.contains(pf)) m_guiFontFamilyCombo->addItem(pf);
    }
    m_guiFontFamilyCombo->insertSeparator(m_guiFontFamilyCombo->count());
    for (const QString& f : fams) {
        if (!preferred.contains(f)) m_guiFontFamilyCombo->addItem(f);
    }
    connect(m_guiFontFamilyCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        markCustomTheme();
        m_workingThemeColors.fontFamily = val;
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontFamilyCombo, 0, 1, 1, 3);

    fontLayout->addWidget(new QLabel("Font Size:"), 1, 0);
    m_guiFontSizeSpin = new QSpinBox(fontGroup);
    m_guiFontSizeSpin->setRange(9, 24);
    m_guiFontSizeSpin->setSuffix(" px");
    connect(m_guiFontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        markCustomTheme();
        m_workingThemeColors.fontSize = QString("%1px").arg(val);
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontSizeSpin, 1, 1);

    fontLayout->addWidget(new QLabel("Font Weight:"), 1, 2);
    m_guiFontWeightCombo = new QComboBox(fontGroup);
    m_guiFontWeightCombo->addItems({"normal", "medium", "demibold", "bold"});
    connect(m_guiFontWeightCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        markCustomTheme();
        m_workingThemeColors.fontWeight = val;
        updatePreview();
    });
    fontLayout->addWidget(m_guiFontWeightCombo, 1, 3);

    fontLayout->addWidget(new QLabel("Border Radius:"), 2, 0);
    m_borderRadiusSpin = new QSpinBox(fontGroup);
    m_borderRadiusSpin->setRange(0, 16);
    m_borderRadiusSpin->setSuffix(" px");
    connect(m_borderRadiusSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        markCustomTheme();
        m_workingThemeColors.borderRadius = QString("%1px").arg(val);
        updatePreview();
    });
    fontLayout->addWidget(m_borderRadiusSpin, 2, 1);
    layout->addWidget(fontGroup);

    // Surfaces & Backgrounds Group
    auto surfGroup = new QGroupBox("Surfaces && Backgrounds", container);
    auto surfLayout = new QGridLayout(surfGroup);

    auto addColorRow = [this](QGridLayout* gl, int row, const QString& label, const QString& key, const QString& defaultHex) {
        gl->addWidget(new QLabel(label), row, 0);
        auto btn = new ColorButton(defaultHex);
        m_uiColorButtons[key] = btn;
        connect(btn, &ColorButton::colorChanged, this, [this, key](const QString& hex) {
            markCustomTheme();
            if (key == "bgBase") m_workingThemeColors.bgBase = hex;
            else if (key == "bgSurface") m_workingThemeColors.bgSurface = hex;
            else if (key == "bgElevated") m_workingThemeColors.bgElevated = hex;
            else if (key == "bgActive") m_workingThemeColors.bgActive = hex;
            else if (key == "bgHeaderActive") m_workingThemeColors.bgHeaderActive = hex;
            else if (key == "bgHeaderInactive") m_workingThemeColors.bgHeaderInactive = hex;
            else if (key == "textPrimary") m_workingThemeColors.textPrimary = hex;
            else if (key == "textSecondary") m_workingThemeColors.textSecondary = hex;
            else if (key == "textMuted") m_workingThemeColors.textMuted = hex;
            else if (key == "textDim") m_workingThemeColors.textDim = hex;
            else if (key == "borderDefault") m_workingThemeColors.borderDefault = hex;
            else if (key == "borderHeader") m_workingThemeColors.borderHeader = hex;
            else if (key == "borderActive") m_workingThemeColors.borderActive = hex;
            else if (key == "borderSubtle") m_workingThemeColors.borderSubtle = hex;
            else if (key == "accentBlue") m_workingThemeColors.accentBlue = hex;
            else if (key == "accentBlueDark") m_workingThemeColors.accentBlueDark = hex;
            else if (key == "accentBlueHover") m_workingThemeColors.accentBlueHover = hex;
            else if (key == "accentBlueLight") m_workingThemeColors.accentBlueLight = hex;
            else if (key == "statusGreen") m_workingThemeColors.statusGreen = hex;
            else if (key == "statusYellow") m_workingThemeColors.statusYellow = hex;
            else if (key == "statusRed") m_workingThemeColors.statusRed = hex;
            else if (key == "statusGray") m_workingThemeColors.statusGray = hex;
            updatePreview();
        });
        gl->addWidget(btn, row, 1);
    };

    addColorRow(surfLayout, 0, "Base Window:", "bgBase", m_workingThemeColors.bgBase);
    addColorRow(surfLayout, 1, "Surface (Panels):", "bgSurface", m_workingThemeColors.bgSurface);
    addColorRow(surfLayout, 2, "Elevated (Dialogs):", "bgElevated", m_workingThemeColors.bgElevated);
    addColorRow(surfLayout, 3, "Active View/Tab:", "bgActive", m_workingThemeColors.bgActive);
    addColorRow(surfLayout, 4, "Active Header:", "bgHeaderActive", m_workingThemeColors.bgHeaderActive);
    addColorRow(surfLayout, 5, "Inactive Header:", "bgHeaderInactive", m_workingThemeColors.bgHeaderInactive);
    layout->addWidget(surfGroup);

    // Text & Accents Group
    auto textGroup = new QGroupBox("Typography && Accents", container);
    auto textLayout = new QGridLayout(textGroup);
    addColorRow(textLayout, 0, "Primary Text:", "textPrimary", m_workingThemeColors.textPrimary);
    addColorRow(textLayout, 1, "Secondary Text:", "textSecondary", m_workingThemeColors.textSecondary);
    addColorRow(textLayout, 2, "Muted Text:", "textMuted", m_workingThemeColors.textMuted);
    addColorRow(textLayout, 3, "Accent Primary:", "accentBlue", m_workingThemeColors.accentBlue);
    addColorRow(textLayout, 4, "Button Fill:", "accentBlueDark", m_workingThemeColors.accentBlueDark);
    addColorRow(textLayout, 5, "Button Hover:", "accentBlueHover", m_workingThemeColors.accentBlueHover);
    layout->addWidget(textGroup);

    // Borders & Status
    auto statusGroup = new QGroupBox("Borders && Status Indicators", container);
    auto statusLayout = new QGridLayout(statusGroup);
    addColorRow(statusLayout, 0, "Default Border:", "borderDefault", m_workingThemeColors.borderDefault);
    addColorRow(statusLayout, 1, "Active/Focus Border:", "borderActive", m_workingThemeColors.borderActive);
    addColorRow(statusLayout, 2, "Connected / Success:", "statusGreen", m_workingThemeColors.statusGreen);
    addColorRow(statusLayout, 3, "Warning / Connecting:", "statusYellow", m_workingThemeColors.statusYellow);
    addColorRow(statusLayout, 4, "Error / Disconnected:", "statusRed", m_workingThemeColors.statusRed);
    addColorRow(statusLayout, 5, "Idle / Inactive:", "statusGray", m_workingThemeColors.statusGray);
    layout->addWidget(statusGroup);

    layout->addStretch(1);
    scroll->setWidget(container);
    tabLayout->addWidget(scroll, 1);
    return tabWidget;
}

// ============================================================================
// Tab 3: Terminal
// ============================================================================

QWidget* PreferencesDialog::createTerminalTab() {
    auto tabWidget = new QWidget();
    auto tabLayout = new QVBoxLayout(tabWidget);
    tabLayout->setContentsMargins(8, 8, 8, 8);
    tabLayout->setSpacing(10);

    tabLayout->addWidget(createTerminalPreviewGroup(tabWidget));

    auto scroll = new QScrollArea(tabWidget);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(12);

    // Terminal Font Group
    auto fontGroup = new QGroupBox("Terminal Font && Metrics", container);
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
        m_workingThemeColors.terminalFontFamily = val;
        updatePreview();
    });
    fontLayout->addWidget(m_terminalFontFamilyCombo, 0, 1, 1, 3);

    fontLayout->addWidget(new QLabel("Font Size:"), 1, 0);
    m_terminalFontSizeSpin = new QSpinBox(fontGroup);
    m_terminalFontSizeSpin->setRange(8, 36);
    m_terminalFontSizeSpin->setSuffix(" pt");
    connect(m_terminalFontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        m_workingThemeColors.terminalFontSize = val;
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
        m_workingThemeColors.terminalLineSpacing = val;
        updatePreview();
    });
    fontLayout->addWidget(m_terminalLineSpacingSpin, 1, 3);
    layout->addWidget(fontGroup);

    // Terminal Viewport Colors Group
    auto colorGroup = new QGroupBox("Terminal Viewport && Text Colors", container);
    auto colorLayout = new QGridLayout(colorGroup);

    colorLayout->addWidget(new QLabel("Default Background:"), 0, 0);
    m_termBgBtn = new ColorButton(m_workingThemeColors.terminalBgColor);
    connect(m_termBgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        markCustomTheme();
        m_workingThemeColors.terminalBgColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termBgBtn, 0, 1);

    colorLayout->addWidget(new QLabel("Default Foreground:"), 1, 0);
    m_termFgBtn = new ColorButton(m_workingThemeColors.terminalFgColor);
    connect(m_termFgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        markCustomTheme();
        m_workingThemeColors.terminalFgColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termFgBtn, 1, 1);

    colorLayout->addWidget(new QLabel("Cursor Color:"), 2, 0);
    m_termCursorBtn = new ColorButton(m_workingThemeColors.terminalCursorColor);
    connect(m_termCursorBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        markCustomTheme();
        m_workingThemeColors.terminalCursorColor = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorBtn, 2, 1);

    colorLayout->addWidget(new QLabel("Cursor Shape:"), 3, 0);
    m_termCursorShapeCombo = new QComboBox(colorGroup);
    m_termCursorShapeCombo->addItems({"Block", "Bar", "Underline"});
    connect(m_termCursorShapeCombo, &QComboBox::currentTextChanged, this, [this](const QString& val) {
        m_workingThemeColors.terminalCursorShape = val;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorShapeCombo, 3, 1);

    m_termCursorBlinkCheck = new QCheckBox("Cursor Blinking Enabled", colorGroup);
    connect(m_termCursorBlinkCheck, &QCheckBox::toggled, this, [this](bool val) {
        m_workingThemeColors.terminalCursorBlink = val;
        updatePreview();
    });
    colorLayout->addWidget(m_termCursorBlinkCheck, 4, 0, 1, 2);

    colorLayout->addWidget(new QLabel("Selection Highlight:"), 5, 0);
    m_termSelectionBgBtn = new ColorButton(m_workingThemeColors.terminalSelectionBg);
    connect(m_termSelectionBgBtn, &ColorButton::colorChanged, this, [this](const QString& hex) {
        markCustomTheme();
        m_workingThemeColors.terminalSelectionBg = hex;
        updatePreview();
    });
    colorLayout->addWidget(m_termSelectionBgBtn, 5, 1);
    layout->addWidget(colorGroup);

    // 16 ANSI Palette Colors Group
    auto ansiGroup = new QGroupBox("Standard 16-Color ANSI Palette", container);
    auto ansiGrid = new QGridLayout(ansiGroup);
    ansiGrid->setSpacing(8);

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

        ansiGrid->addWidget(new QLabel(names[i]), r, col);
        auto btn = new ColorButton("#ffffff");
        m_ansiButtons[i] = btn;
        connect(btn, &ColorButton::colorChanged, this, [this, i](const QString& hex) {
            markCustomTheme();
            switch (i) {
                case 0: m_workingThemeColors.ansiBlack = hex; break;
                case 1: m_workingThemeColors.ansiRed = hex; break;
                case 2: m_workingThemeColors.ansiGreen = hex; break;
                case 3: m_workingThemeColors.ansiYellow = hex; break;
                case 4: m_workingThemeColors.ansiBlue = hex; break;
                case 5: m_workingThemeColors.ansiMagenta = hex; break;
                case 6: m_workingThemeColors.ansiCyan = hex; break;
                case 7: m_workingThemeColors.ansiWhite = hex; break;
                case 8: m_workingThemeColors.ansiBrightBlack = hex; break;
                case 9: m_workingThemeColors.ansiBrightRed = hex; break;
                case 10: m_workingThemeColors.ansiBrightGreen = hex; break;
                case 11: m_workingThemeColors.ansiBrightYellow = hex; break;
                case 12: m_workingThemeColors.ansiBrightBlue = hex; break;
                case 13: m_workingThemeColors.ansiBrightMagenta = hex; break;
                case 14: m_workingThemeColors.ansiBrightCyan = hex; break;
                case 15: m_workingThemeColors.ansiBrightWhite = hex; break;
            }
            updatePreview();
        });
        ansiGrid->addWidget(btn, r, col + 1);
    }
    layout->addWidget(ansiGroup);

    layout->addStretch(1);
    scroll->setWidget(container);
    tabLayout->addWidget(scroll, 1);
    return tabWidget;
}

// ============================================================================
// Tab 4: Logging
// ============================================================================

QWidget* PreferencesDialog::createLoggingTab() {
    auto scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(12);

    const auto& c = Theme::colors();
    QString helpStyle = QString("color: %1; font-size: 11px;").arg(c.textMuted);

    // Log Directory Group
    auto dirGroup = new QGroupBox("Default Log Directory", container);
    auto dirLayout = new QVBoxLayout(dirGroup);
    dirLayout->setSpacing(8);

    auto dirRow = new QHBoxLayout();
    m_logDirEdit = new QLineEdit(dirGroup);
    dirRow->addWidget(m_logDirEdit, 1);

    m_browseLogDirBtn = new QToolButton(dirGroup);
    m_browseLogDirBtn->setText("Browse...");
    connect(m_browseLogDirBtn, &QToolButton::clicked, this, &PreferencesDialog::onBrowseLogDirectory);
    dirRow->addWidget(m_browseLogDirBtn);

    m_openLogDirBtn = new QToolButton(dirGroup);
    m_openLogDirBtn->setText("Open Folder");
    connect(m_openLogDirBtn, &QToolButton::clicked, this, &PreferencesDialog::onOpenLogDirectory);
    dirRow->addWidget(m_openLogDirBtn);
    dirLayout->addLayout(dirRow);
    layout->addWidget(dirGroup);

    // Log Output Mode Group
    auto modeGroup = new QGroupBox("Log File Format && Timestamps", container);
    auto modeLayout = new QFormLayout(modeGroup);
    modeLayout->setLabelAlignment(Qt::AlignRight);
    modeLayout->setSpacing(10);

    m_logModeCombo = new QComboBox(modeGroup);
    m_logModeCombo->addItem("Plain (Clean printable text)", "Plain");
    m_logModeCombo->addItem("Raw (Includes ANSI escape sequences & control codes)", "Raw");
    m_logModeCombo->addItem("Timestamped (Prepends date/time to every line)", "Timestamped");
    modeLayout->addRow("Log Mode:", m_logModeCombo);

    m_timestampEdit = new QLineEdit(modeGroup);
    connect(m_timestampEdit, &QLineEdit::textChanged, this, &PreferencesDialog::onTimestampFormatChanged);
    modeLayout->addRow("Timestamp Format:", m_timestampEdit);

    m_timestampPreviewLabel = new QLabel(modeGroup);
    m_timestampPreviewLabel->setStyleSheet(helpStyle);
    modeLayout->addRow("Preview:", m_timestampPreviewLabel);

    m_patternEdit = new QLineEdit(modeGroup);
    modeLayout->addRow("Filename Pattern:", m_patternEdit);

    auto patternHelp = new QLabel(
        "Supported pattern macros:\n"
        "  %Y : 4-digit Year     %h : Hour (24h)     %n : Session Name\n"
        "  %M : 2-digit Month    %m : Minute         %H : Remote Host\n"
        "  %D : 2-digit Day      %s : Second",
        modeGroup
    );
    patternHelp->setStyleSheet(helpStyle);
    modeLayout->addRow("", patternHelp);
    layout->addWidget(modeGroup);

    // Automation Checkboxes
    auto autoGroup = new QGroupBox("Automation", container);
    auto autoLayout = new QVBoxLayout(autoGroup);
    m_autoLogCheck = new QCheckBox("Automatically start logging for new terminal sessions", autoGroup);
    m_logAppendCheck = new QCheckBox("Append to existing log files instead of overwriting", autoGroup);
    autoLayout->addWidget(m_autoLogCheck);
    autoLayout->addWidget(m_logAppendCheck);
    layout->addWidget(autoGroup);

    layout->addStretch(1);
    scroll->setWidget(container);
    return scroll;
}

// ============================================================================
// Live Preview Panel
// ============================================================================

QWidget* PreferencesDialog::createUiPreviewGroup(QWidget* parent) {
    m_uiPreviewWidget = new QGroupBox("Real-Time UI Preview", parent);
    auto uiPrevLayout = new QHBoxLayout(m_uiPreviewWidget);
    uiPrevLayout->setSpacing(12);

    m_previewTabLabel = new QLabel("  SSH: production-server  x  ", m_uiPreviewWidget);
    uiPrevLayout->addWidget(m_previewTabLabel);

    m_previewButton = new QPushButton("Action Button", m_uiPreviewWidget);
    uiPrevLayout->addWidget(m_previewButton);

    m_previewStatusDot = new QLabel(m_uiPreviewWidget);
    m_previewStatusDot->setFixedSize(10, 10);
    uiPrevLayout->addWidget(m_previewStatusDot);
    uiPrevLayout->addWidget(new QLabel("Connected", m_uiPreviewWidget));
    uiPrevLayout->addStretch(1);

    return m_uiPreviewWidget;
}

QWidget* PreferencesDialog::createTerminalPreviewGroup(QWidget* parent) {
    auto termGroup = new QGroupBox("Real-Time Terminal Viewport Preview", parent);
    auto termLayout = new QVBoxLayout(termGroup);

    m_terminalPreviewLabel = new QLabel(termGroup);
    m_terminalPreviewLabel->setWordWrap(true);
    m_terminalPreviewLabel->setTextFormat(Qt::RichText);
    m_terminalPreviewLabel->setMinimumHeight(145);
    m_terminalPreviewLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    termLayout->addWidget(m_terminalPreviewLabel);

    return termGroup;
}

// ============================================================================
// Data Synchronization & Slots
// ============================================================================

void PreferencesDialog::markCustomTheme() {
    if (m_presetCombo) {
        int idx = m_presetCombo->findData("custom");
        if (idx >= 0 && m_presetCombo->currentIndex() != idx) {
            m_presetCombo->blockSignals(true);
            m_presetCombo->setCurrentIndex(idx);
            m_presetCombo->blockSignals(false);
        }
    }
}

void PreferencesDialog::populatePresets() {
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

void PreferencesDialog::syncUiFromWorkingConfig() {
    // Preset Combo
    if (m_presetCombo) {
        m_presetCombo->blockSignals(true);
        QString currentTheme = AppConfig::instance().theme;
        QString code = Theme::presetToString(Theme::presetFromString(currentTheme));
        if (currentTheme.toLower() == "custom") code = "custom";
        int pIdx = m_presetCombo->findData(code);
        if (pIdx >= 0) {
            m_presetCombo->setCurrentIndex(pIdx);
        } else {
            int cIdx = m_presetCombo->findData("custom");
            if (cIdx >= 0) m_presetCombo->setCurrentIndex(cIdx);
        }
        m_presetCombo->blockSignals(false);
    }

    // General Tab
    if (m_sessionsFileEdit) m_sessionsFileEdit->setText(m_workingSessionConfigPath);
    if (m_sshModeCombo) {
        int idx = m_sshModeCombo->findData(m_workingSshMode);
        if (idx >= 0) m_sshModeCombo->setCurrentIndex(idx);
    }
    if (m_customSshEdit) {
        m_customSshEdit->setText(m_workingCustomSshPath);
        m_customSshEdit->setEnabled(m_workingSshMode == "Custom");
        if (m_browseSshBtn) m_browseSshBtn->setEnabled(m_workingSshMode == "Custom");
    }

    // UI Tab Fonts
    if (m_guiFontFamilyCombo) {
        int idx = m_guiFontFamilyCombo->findText(m_workingThemeColors.fontFamily);
        if (idx >= 0) m_guiFontFamilyCombo->setCurrentIndex(idx);
        else m_guiFontFamilyCombo->setEditText(m_workingThemeColors.fontFamily);
    }
    if (m_guiFontSizeSpin) {
        QString s = m_workingThemeColors.fontSize;
        s.remove("px");
        m_guiFontSizeSpin->setValue(s.toInt() > 0 ? s.toInt() : 12);
    }
    if (m_guiFontWeightCombo) {
        int idx = m_guiFontWeightCombo->findText(m_workingThemeColors.fontWeight);
        if (idx >= 0) m_guiFontWeightCombo->setCurrentIndex(idx);
    }
    if (m_borderRadiusSpin) {
        QString s = m_workingThemeColors.borderRadius;
        s.remove("px");
        m_borderRadiusSpin->setValue(s.toInt());
    }

    // UI Color buttons
    auto setBtn = [this](const QString& key, const QString& hex) {
        if (m_uiColorButtons.contains(key)) {
            m_uiColorButtons[key]->setColorHex(hex);
        }
    };
    setBtn("bgBase", m_workingThemeColors.bgBase);
    setBtn("bgSurface", m_workingThemeColors.bgSurface);
    setBtn("bgElevated", m_workingThemeColors.bgElevated);
    setBtn("bgActive", m_workingThemeColors.bgActive);
    setBtn("bgHeaderActive", m_workingThemeColors.bgHeaderActive);
    setBtn("bgHeaderInactive", m_workingThemeColors.bgHeaderInactive);
    setBtn("textPrimary", m_workingThemeColors.textPrimary);
    setBtn("textSecondary", m_workingThemeColors.textSecondary);
    setBtn("textMuted", m_workingThemeColors.textMuted);
    setBtn("textDim", m_workingThemeColors.textDim);
    setBtn("borderDefault", m_workingThemeColors.borderDefault);
    setBtn("borderHeader", m_workingThemeColors.borderHeader);
    setBtn("borderActive", m_workingThemeColors.borderActive);
    setBtn("borderSubtle", m_workingThemeColors.borderSubtle);
    setBtn("accentBlue", m_workingThemeColors.accentBlue);
    setBtn("accentBlueDark", m_workingThemeColors.accentBlueDark);
    setBtn("accentBlueHover", m_workingThemeColors.accentBlueHover);
    setBtn("accentBlueLight", m_workingThemeColors.accentBlueLight);
    setBtn("statusGreen", m_workingThemeColors.statusGreen);
    setBtn("statusYellow", m_workingThemeColors.statusYellow);
    setBtn("statusRed", m_workingThemeColors.statusRed);
    setBtn("statusGray", m_workingThemeColors.statusGray);

    // Terminal settings
    if (m_terminalFontFamilyCombo) {
        int idx = m_terminalFontFamilyCombo->findText(m_workingThemeColors.terminalFontFamily);
        if (idx >= 0) m_terminalFontFamilyCombo->setCurrentIndex(idx);
        else m_terminalFontFamilyCombo->setEditText(m_workingThemeColors.terminalFontFamily);
    }
    if (m_terminalFontSizeSpin) {
        m_terminalFontSizeSpin->setValue(m_workingThemeColors.terminalFontSize > 0 ? m_workingThemeColors.terminalFontSize : 11);
    }
    if (m_terminalLineSpacingSpin) {
        m_terminalLineSpacingSpin->setValue(m_workingThemeColors.terminalLineSpacing >= 0.5 ? m_workingThemeColors.terminalLineSpacing : 1.0);
    }
    if (m_termBgBtn) m_termBgBtn->setColorHex(m_workingThemeColors.terminalBgColor);
    if (m_termFgBtn) m_termFgBtn->setColorHex(m_workingThemeColors.terminalFgColor);
    if (m_termCursorBtn) m_termCursorBtn->setColorHex(m_workingThemeColors.terminalCursorColor);
    if (m_termCursorShapeCombo) {
        int idx = m_termCursorShapeCombo->findText(m_workingThemeColors.terminalCursorShape);
        if (idx >= 0) m_termCursorShapeCombo->setCurrentIndex(idx);
    }
    if (m_termCursorBlinkCheck) {
        m_termCursorBlinkCheck->setChecked(m_workingThemeColors.terminalCursorBlink);
    }
    if (m_termSelectionBgBtn) m_termSelectionBgBtn->setColorHex(m_workingThemeColors.terminalSelectionBg);

    // ANSI buttons
    if (m_ansiButtons.size() >= 16) {
        m_ansiButtons[0]->setColorHex(m_workingThemeColors.ansiBlack);
        m_ansiButtons[1]->setColorHex(m_workingThemeColors.ansiRed);
        m_ansiButtons[2]->setColorHex(m_workingThemeColors.ansiGreen);
        m_ansiButtons[3]->setColorHex(m_workingThemeColors.ansiYellow);
        m_ansiButtons[4]->setColorHex(m_workingThemeColors.ansiBlue);
        m_ansiButtons[5]->setColorHex(m_workingThemeColors.ansiMagenta);
        m_ansiButtons[6]->setColorHex(m_workingThemeColors.ansiCyan);
        m_ansiButtons[7]->setColorHex(m_workingThemeColors.ansiWhite);
        m_ansiButtons[8]->setColorHex(m_workingThemeColors.ansiBrightBlack);
        m_ansiButtons[9]->setColorHex(m_workingThemeColors.ansiBrightRed);
        m_ansiButtons[10]->setColorHex(m_workingThemeColors.ansiBrightGreen);
        m_ansiButtons[11]->setColorHex(m_workingThemeColors.ansiBrightYellow);
        m_ansiButtons[12]->setColorHex(m_workingThemeColors.ansiBrightBlue);
        m_ansiButtons[13]->setColorHex(m_workingThemeColors.ansiBrightMagenta);
        m_ansiButtons[14]->setColorHex(m_workingThemeColors.ansiBrightCyan);
        m_ansiButtons[15]->setColorHex(m_workingThemeColors.ansiBrightWhite);
    }

    // Logging Tab
    if (m_logDirEdit) m_logDirEdit->setText(m_workingLogging.defaultLogDirectory);
    if (m_logModeCombo) {
        int idx = m_logModeCombo->findData(m_workingLogging.defaultLogMode);
        if (idx >= 0) m_logModeCombo->setCurrentIndex(idx);
    }
    if (m_timestampEdit) m_timestampEdit->setText(m_workingLogging.timestampFormat);
    if (m_patternEdit) m_patternEdit->setText(m_workingLogging.defaultLogFileNamePattern);
    if (m_autoLogCheck) m_autoLogCheck->setChecked(m_workingLogging.autoLog);
    if (m_logAppendCheck) m_logAppendCheck->setChecked(m_workingLogging.logAppend);
    onTimestampFormatChanged(m_workingLogging.timestampFormat);
}

void PreferencesDialog::syncWorkingConfigFromUi() {
    // General
    if (m_sessionsFileEdit) m_workingSessionConfigPath = m_sessionsFileEdit->text().trimmed();
    if (m_sshModeCombo) m_workingSshMode = m_sshModeCombo->currentData().toString();
    if (m_customSshEdit) m_workingCustomSshPath = m_customSshEdit->text().trimmed();

    // UI Typography & Geometry
    if (m_guiFontFamilyCombo) m_workingThemeColors.fontFamily = m_guiFontFamilyCombo->currentText().trimmed();
    if (m_guiFontSizeSpin) m_workingThemeColors.fontSize = QString("%1px").arg(m_guiFontSizeSpin->value());
    if (m_guiFontWeightCombo) m_workingThemeColors.fontWeight = m_guiFontWeightCombo->currentText();
    if (m_borderRadiusSpin) m_workingThemeColors.borderRadius = QString("%1px").arg(m_borderRadiusSpin->value());

    // Terminal Typography & Viewport
    if (m_terminalFontFamilyCombo) m_workingThemeColors.terminalFontFamily = m_terminalFontFamilyCombo->currentText().trimmed();
    if (m_terminalFontSizeSpin) m_workingThemeColors.terminalFontSize = m_terminalFontSizeSpin->value();
    if (m_terminalLineSpacingSpin) m_workingThemeColors.terminalLineSpacing = m_terminalLineSpacingSpin->value();
    if (m_termCursorShapeCombo) m_workingThemeColors.terminalCursorShape = m_termCursorShapeCombo->currentText();
    if (m_termCursorBlinkCheck) m_workingThemeColors.terminalCursorBlink = m_termCursorBlinkCheck->isChecked();

    // Logging
    if (m_logDirEdit) m_workingLogging.defaultLogDirectory = m_logDirEdit->text().trimmed();
    if (m_logModeCombo) m_workingLogging.defaultLogMode = m_logModeCombo->currentData().toString();
    if (m_timestampEdit) m_workingLogging.timestampFormat = m_timestampEdit->text();
    if (m_patternEdit) m_workingLogging.defaultLogFileNamePattern = m_patternEdit->text().trimmed();
    if (m_autoLogCheck) m_workingLogging.autoLog = m_autoLogCheck->isChecked();
    if (m_logAppendCheck) m_workingLogging.logAppend = m_logAppendCheck->isChecked();
}

void PreferencesDialog::updatePreview() {
    // 1. Update UI Preview Box
    if (m_uiPreviewWidget) {
        m_uiPreviewWidget->setStyleSheet(QString(
            "QGroupBox {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3;"
            "  color: %4;"
            "  padding: 10px;"
            "}"
        ).arg(m_workingThemeColors.bgSurface, m_workingThemeColors.borderDefault, m_workingThemeColors.borderRadius, m_workingThemeColors.textPrimary));
    }

    if (m_previewTabLabel) {
        m_previewTabLabel->setStyleSheet(QString(
            "background-color: %1; color: %2; border: 1px solid %3; border-radius: %4; padding: 4px 8px; font-weight: bold;"
        ).arg(m_workingThemeColors.bgActive, m_workingThemeColors.textPrimary, m_workingThemeColors.borderActive, m_workingThemeColors.borderRadius));
    }

    if (m_previewButton) {
        m_previewButton->setStyleSheet(QString(
            "background-color: %1; color: #ffffff; border: none; border-radius: %2; padding: 6px 12px; font-weight: bold;"
        ).arg(m_workingThemeColors.accentBlueDark, m_workingThemeColors.borderRadius));
    }

    if (m_previewStatusDot) {
        m_previewStatusDot->setStyleSheet(QString(
            "background-color: %1; border-radius: 5px;"
        ).arg(m_workingThemeColors.statusGreen));
    }

    // 2. Update Terminal Preview Rich Text
    if (m_terminalPreviewLabel) {
        QString termBg = m_workingThemeColors.terminalBgColor;
        QString termFg = m_workingThemeColors.terminalFgColor;
        QString termFont = m_workingThemeColors.terminalFontFamily;
        if (termFont.isEmpty()) termFont = "monospace";
        int termSize = m_workingThemeColors.terminalFontSize > 0 ? m_workingThemeColors.terminalFontSize : 11;
        double lineSpacing = m_workingThemeColors.terminalLineSpacing >= 0.5 ? m_workingThemeColors.terminalLineSpacing : 1.0;

        QString cBlue = m_workingThemeColors.ansiBlue;
        QString cGreen = m_workingThemeColors.ansiGreen;
        QString cRed = m_workingThemeColors.ansiRed;
        QString cYellow = m_workingThemeColors.ansiYellow;
        QString cCursor = m_workingThemeColors.terminalCursorColor;
        QString cSel = m_workingThemeColors.terminalSelectionBg;

        QString html = QString(
            "<div style=\"background-color: %1; color: %2; font-family: '%3', monospace; font-size: %4pt; line-height: %5; padding: 8px; border-radius: 4px;\">"
            "<span style=\"color: %6; font-weight: bold;\">user@niceterm</span>:<span style=\"color: %7;\">~/workspace</span>$ ls -la<br/>"
            "<span style=\"color: %8;\">drwxr-xr-x</span>  4 user user 4096 Nov 17 <span style=\"color: %7; font-weight: bold;\">buildkit</span><br/>"
            "<span style=\"color: %8;\">-rw-r--r--</span>  1 user user 1824 Nov 17 <span style=\"background-color: %9; color: #ffffff;\">CMakeLists.txt</span><br/>"
            "<span style=\"color: %8;\">-rwxr-xr-x</span>  1 user user 8940 Nov 17 <span style=\"color: %6; font-weight: bold;\">run_tests.sh</span><br/>"
            "<span style=\"color: %10;\">[OK]</span> 0 errors detected<br/>"
            "<span style=\"color: %6; font-weight: bold;\">user@niceterm</span>:<span style=\"color: %7;\">~/workspace</span>$ git status<span style=\"background-color: %11; color: %1;\">&nbsp;</span>"
            "</div>"
        ).arg(termBg, termFg, termFont)
         .arg(termSize).arg(lineSpacing)
         .arg(cGreen, cBlue, m_workingThemeColors.ansiBrightBlack, cSel, cYellow, cCursor);

        m_terminalPreviewLabel->setText(html);
    }
}

// Preset slots
void PreferencesDialog::onPresetChanged(int index) {
    QString presetCode = m_presetCombo->itemData(index).toString();
    if (presetCode == "custom") return;

    ThemePreset preset = Theme::presetFromString(presetCode);
    m_workingThemeColors = Theme::getPresetColors(preset);
    syncUiFromWorkingConfig();
    updatePreview();
}

void PreferencesDialog::onResetToPreset() {
    onPresetChanged(m_presetCombo->currentIndex());
}

void PreferencesDialog::onImportThemeJson() {
    QString path = QFileDialog::getOpenFileName(this, "Import Theme JSON", QString(), "JSON Files (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;

    Theme::resetToDefault();
    Theme::loadFromJson(doc.object());
    m_workingThemeColors = Theme::colors();

    int customIdx = m_presetCombo->findData("custom");
    if (customIdx >= 0) m_presetCombo->setCurrentIndex(customIdx);

    syncUiFromWorkingConfig();
    updatePreview();
}

void PreferencesDialog::onExportThemeJson() {
    QString path = QFileDialog::getSaveFileName(this, "Export Theme JSON", "theme-custom.json", "JSON Files (*.json)");
    if (path.isEmpty()) return;

    QJsonObject json;
    json["bgBase"] = m_workingThemeColors.bgBase;
    json["bgSurface"] = m_workingThemeColors.bgSurface;
    json["bgElevated"] = m_workingThemeColors.bgElevated;
    json["bgActive"] = m_workingThemeColors.bgActive;
    json["bgHeaderActive"] = m_workingThemeColors.bgHeaderActive;
    json["bgHeaderInactive"] = m_workingThemeColors.bgHeaderInactive;
    json["textPrimary"] = m_workingThemeColors.textPrimary;
    json["textSecondary"] = m_workingThemeColors.textSecondary;
    json["textMuted"] = m_workingThemeColors.textMuted;
    json["textDim"] = m_workingThemeColors.textDim;
    json["borderDefault"] = m_workingThemeColors.borderDefault;
    json["borderHeader"] = m_workingThemeColors.borderHeader;
    json["borderActive"] = m_workingThemeColors.borderActive;
    json["borderFocus"] = m_workingThemeColors.borderFocus;
    json["borderSubtle"] = m_workingThemeColors.borderSubtle;
    json["accentBlue"] = m_workingThemeColors.accentBlue;
    json["accentBlueDark"] = m_workingThemeColors.accentBlueDark;
    json["accentBlueHover"] = m_workingThemeColors.accentBlueHover;
    json["accentBlueLight"] = m_workingThemeColors.accentBlueLight;
    json["statusGreen"] = m_workingThemeColors.statusGreen;
    json["statusYellow"] = m_workingThemeColors.statusYellow;
    json["statusRed"] = m_workingThemeColors.statusRed;
    json["statusGray"] = m_workingThemeColors.statusGray;
    json["badgeTotpBg"] = m_workingThemeColors.badgeTotpBg;
    json["badgeTotpBorder"] = m_workingThemeColors.badgeTotpBorder;
    json["badgeTotpText"] = m_workingThemeColors.badgeTotpText;
    json["fontFamily"] = m_workingThemeColors.fontFamily;
    json["fontSize"] = m_workingThemeColors.fontSize;
    json["fontWeight"] = m_workingThemeColors.fontWeight;
    json["terminalFontFamily"] = m_workingThemeColors.terminalFontFamily;
    json["terminalFontSize"] = m_workingThemeColors.terminalFontSize;
    json["terminalFontWeight"] = m_workingThemeColors.terminalFontWeight;
    json["terminalLineSpacing"] = m_workingThemeColors.terminalLineSpacing;
    json["borderRadius"] = m_workingThemeColors.borderRadius;
    json["iconTheme"] = m_workingThemeColors.iconTheme;
    json["iconColor"] = m_workingThemeColors.iconColor;
    json["iconColorMuted"] = m_workingThemeColors.iconColorMuted;
    json["iconColorAccent"] = m_workingThemeColors.iconColorAccent;
    json["terminalBgColor"] = m_workingThemeColors.terminalBgColor;
    json["terminalFgColor"] = m_workingThemeColors.terminalFgColor;
    json["terminalCursorColor"] = m_workingThemeColors.terminalCursorColor;
    json["terminalCursorShape"] = m_workingThemeColors.terminalCursorShape;
    json["terminalCursorBlink"] = m_workingThemeColors.terminalCursorBlink;
    json["terminalSelectionBg"] = m_workingThemeColors.terminalSelectionBg;
    json["terminalSelectionFg"] = m_workingThemeColors.terminalSelectionFg;
    json["ansiBlack"] = m_workingThemeColors.ansiBlack;
    json["ansiRed"] = m_workingThemeColors.ansiRed;
    json["ansiGreen"] = m_workingThemeColors.ansiGreen;
    json["ansiYellow"] = m_workingThemeColors.ansiYellow;
    json["ansiBlue"] = m_workingThemeColors.ansiBlue;
    json["ansiMagenta"] = m_workingThemeColors.ansiMagenta;
    json["ansiCyan"] = m_workingThemeColors.ansiCyan;
    json["ansiWhite"] = m_workingThemeColors.ansiWhite;
    json["ansiBrightBlack"] = m_workingThemeColors.ansiBrightBlack;
    json["ansiBrightRed"] = m_workingThemeColors.ansiBrightRed;
    json["ansiBrightGreen"] = m_workingThemeColors.ansiBrightGreen;
    json["ansiBrightYellow"] = m_workingThemeColors.ansiBrightYellow;
    json["ansiBrightBlue"] = m_workingThemeColors.ansiBrightBlue;
    json["ansiBrightMagenta"] = m_workingThemeColors.ansiBrightMagenta;
    json["ansiBrightCyan"] = m_workingThemeColors.ansiBrightCyan;
    json["ansiBrightWhite"] = m_workingThemeColors.ansiBrightWhite;

    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        file.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
        file.close();
    }
}

// General slots
void PreferencesDialog::onBrowseSessionsFile() {
    QString current = m_sessionsFileEdit->text().trimmed();
    if (current.isEmpty()) current = AppConfig::defaultSessionsPath();
    QString path = QFileDialog::getSaveFileName(this, "Select Sessions File", current, "JSON Files (*.json)");
    if (!path.isEmpty()) {
        m_sessionsFileEdit->setText(path);
    }
}

void PreferencesDialog::onBrowseSshBinary() {
    QString path = QFileDialog::getOpenFileName(this, "Select Custom SSH Binary", QString(), "Executables (*)");
    if (!path.isEmpty()) {
        m_customSshEdit->setText(path);
    }
}

void PreferencesDialog::onSshModeChanged(int index) {
    QString mode = m_sshModeCombo->itemData(index).toString();
    bool isCustom = (mode == "Custom");
    m_customSshEdit->setEnabled(isCustom);
    m_browseSshBtn->setEnabled(isCustom);
}

// Logging slots
void PreferencesDialog::onBrowseLogDirectory() {
    QString current = m_logDirEdit->text().trimmed();
    if (current.isEmpty()) current = AppConfig::defaultLogsDirectory();
    QString dir = QFileDialog::getExistingDirectory(this, "Select Default Log Directory", current);
    if (!dir.isEmpty()) {
        m_logDirEdit->setText(dir);
    }
}

void PreferencesDialog::onOpenLogDirectory() {
    QString dir = m_logDirEdit->text().trimmed();
    if (dir.isEmpty()) dir = AppConfig::defaultLogsDirectory();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void PreferencesDialog::onTimestampFormatChanged(const QString& format) {
    if (!m_timestampPreviewLabel) return;
    if (format.isEmpty()) {
        m_timestampPreviewLabel->setText("Preview: (disabled)");
    } else {
        m_timestampPreviewLabel->setText("Preview: " + QDateTime::currentDateTime().toString(format) + "sample terminal output...");
    }
}

// Action slots
void PreferencesDialog::onApplyLive() {
    m_appliedLive = true;
    syncWorkingConfigFromUi();

    // 1. Synchronize Theme
    QJsonObject json;
    json["bgBase"] = m_workingThemeColors.bgBase;
    json["bgSurface"] = m_workingThemeColors.bgSurface;
    json["bgElevated"] = m_workingThemeColors.bgElevated;
    json["bgActive"] = m_workingThemeColors.bgActive;
    json["bgHeaderActive"] = m_workingThemeColors.bgHeaderActive;
    json["bgHeaderInactive"] = m_workingThemeColors.bgHeaderInactive;
    json["textPrimary"] = m_workingThemeColors.textPrimary;
    json["textSecondary"] = m_workingThemeColors.textSecondary;
    json["textMuted"] = m_workingThemeColors.textMuted;
    json["textDim"] = m_workingThemeColors.textDim;
    json["borderDefault"] = m_workingThemeColors.borderDefault;
    json["borderHeader"] = m_workingThemeColors.borderHeader;
    json["borderActive"] = m_workingThemeColors.borderActive;
    json["borderFocus"] = m_workingThemeColors.borderFocus;
    json["borderSubtle"] = m_workingThemeColors.borderSubtle;
    json["accentBlue"] = m_workingThemeColors.accentBlue;
    json["accentBlueDark"] = m_workingThemeColors.accentBlueDark;
    json["accentBlueHover"] = m_workingThemeColors.accentBlueHover;
    json["accentBlueLight"] = m_workingThemeColors.accentBlueLight;
    json["statusGreen"] = m_workingThemeColors.statusGreen;
    json["statusYellow"] = m_workingThemeColors.statusYellow;
    json["statusRed"] = m_workingThemeColors.statusRed;
    json["statusGray"] = m_workingThemeColors.statusGray;
    json["badgeTotpBg"] = m_workingThemeColors.badgeTotpBg;
    json["badgeTotpBorder"] = m_workingThemeColors.badgeTotpBorder;
    json["badgeTotpText"] = m_workingThemeColors.badgeTotpText;
    json["fontFamily"] = m_workingThemeColors.fontFamily;
    json["fontSize"] = m_workingThemeColors.fontSize;
    json["fontWeight"] = m_workingThemeColors.fontWeight;
    json["terminalFontFamily"] = m_workingThemeColors.terminalFontFamily;
    json["terminalFontSize"] = m_workingThemeColors.terminalFontSize;
    json["terminalFontWeight"] = m_workingThemeColors.terminalFontWeight;
    json["terminalLineSpacing"] = m_workingThemeColors.terminalLineSpacing;
    json["borderRadius"] = m_workingThemeColors.borderRadius;
    json["iconTheme"] = m_workingThemeColors.iconTheme;
    json["iconColor"] = m_workingThemeColors.iconColor;
    json["iconColorMuted"] = m_workingThemeColors.iconColorMuted;
    json["iconColorAccent"] = m_workingThemeColors.iconColorAccent;
    json["terminalBgColor"] = m_workingThemeColors.terminalBgColor;
    json["terminalFgColor"] = m_workingThemeColors.terminalFgColor;
    json["terminalCursorColor"] = m_workingThemeColors.terminalCursorColor;
    json["terminalCursorShape"] = m_workingThemeColors.terminalCursorShape;
    json["terminalCursorBlink"] = m_workingThemeColors.terminalCursorBlink;
    json["terminalSelectionBg"] = m_workingThemeColors.terminalSelectionBg;
    json["terminalSelectionFg"] = m_workingThemeColors.terminalSelectionFg;
    json["ansiBlack"] = m_workingThemeColors.ansiBlack;
    json["ansiRed"] = m_workingThemeColors.ansiRed;
    json["ansiGreen"] = m_workingThemeColors.ansiGreen;
    json["ansiYellow"] = m_workingThemeColors.ansiYellow;
    json["ansiBlue"] = m_workingThemeColors.ansiBlue;
    json["ansiMagenta"] = m_workingThemeColors.ansiMagenta;
    json["ansiCyan"] = m_workingThemeColors.ansiCyan;
    json["ansiWhite"] = m_workingThemeColors.ansiWhite;
    json["ansiBrightBlack"] = m_workingThemeColors.ansiBrightBlack;
    json["ansiBrightRed"] = m_workingThemeColors.ansiBrightRed;
    json["ansiBrightGreen"] = m_workingThemeColors.ansiBrightGreen;
    json["ansiBrightYellow"] = m_workingThemeColors.ansiBrightYellow;
    json["ansiBrightBlue"] = m_workingThemeColors.ansiBrightBlue;
    json["ansiBrightMagenta"] = m_workingThemeColors.ansiBrightMagenta;
    json["ansiBrightCyan"] = m_workingThemeColors.ansiBrightCyan;
    json["ansiBrightWhite"] = m_workingThemeColors.ansiBrightWhite;

    Theme::loadFromJson(json);

    // 2. Synchronize AppConfig (Consolidated Single Source of Truth)
    auto& appCfg = AppConfig::instance();
    appCfg.sessionConfigPath = m_workingSessionConfigPath;
    appCfg.sshBinaryMode = m_workingSshMode;
    appCfg.customSshPath = m_workingCustomSshPath;
    appCfg.logging = m_workingLogging;

    appCfg.font.guiFontFamily = m_workingThemeColors.fontFamily;
    appCfg.font.guiFontSize = m_workingThemeColors.fontSize;
    appCfg.font.terminalFontFamily = m_workingThemeColors.terminalFontFamily;
    appCfg.font.terminalFontSize = m_workingThemeColors.terminalFontSize;
    if (m_presetCombo) {
        QString data = m_presetCombo->currentData().toString();
        if (data.isEmpty() || data == "custom") {
            appCfg.theme = "custom";
        } else {
            appCfg.theme = data;
        }
    } else {
        appCfg.theme = "niceterm-dark";
    }

    emit preferencesApplied();
}

void PreferencesDialog::onSaveAsDefault() {
    onApplyLive();
    // Save persistent theme and config to ~/.niceterm/
    Theme::saveTheme(Theme::defaultThemePath());
    AppConfig::instance().save();
}

void PreferencesDialog::onOk() {
    onSaveAsDefault();
    accept();
}

void PreferencesDialog::onCancel() {
    if (!m_appliedLive) {
        reject();
        return;
    }
    // Revert Theme to original snapshot
    Theme::resetToDefault();
    QJsonObject origJson;
    origJson["bgBase"] = m_originalThemeColors.bgBase;
    origJson["bgSurface"] = m_originalThemeColors.bgSurface;
    origJson["bgElevated"] = m_originalThemeColors.bgElevated;
    origJson["bgActive"] = m_originalThemeColors.bgActive;
    origJson["bgHeaderActive"] = m_originalThemeColors.bgHeaderActive;
    origJson["bgHeaderInactive"] = m_originalThemeColors.bgHeaderInactive;
    origJson["textPrimary"] = m_originalThemeColors.textPrimary;
    origJson["textSecondary"] = m_originalThemeColors.textSecondary;
    origJson["textMuted"] = m_originalThemeColors.textMuted;
    origJson["textDim"] = m_originalThemeColors.textDim;
    origJson["borderDefault"] = m_originalThemeColors.borderDefault;
    origJson["borderHeader"] = m_originalThemeColors.borderHeader;
    origJson["borderActive"] = m_originalThemeColors.borderActive;
    origJson["borderFocus"] = m_originalThemeColors.borderFocus;
    origJson["borderSubtle"] = m_originalThemeColors.borderSubtle;
    origJson["accentBlue"] = m_originalThemeColors.accentBlue;
    origJson["accentBlueDark"] = m_originalThemeColors.accentBlueDark;
    origJson["accentBlueHover"] = m_originalThemeColors.accentBlueHover;
    origJson["accentBlueLight"] = m_originalThemeColors.accentBlueLight;
    origJson["statusGreen"] = m_originalThemeColors.statusGreen;
    origJson["statusYellow"] = m_originalThemeColors.statusYellow;
    origJson["statusRed"] = m_originalThemeColors.statusRed;
    origJson["statusGray"] = m_originalThemeColors.statusGray;
    origJson["badgeTotpBg"] = m_originalThemeColors.badgeTotpBg;
    origJson["badgeTotpBorder"] = m_originalThemeColors.badgeTotpBorder;
    origJson["badgeTotpText"] = m_originalThemeColors.badgeTotpText;
    origJson["fontFamily"] = m_originalThemeColors.fontFamily;
    origJson["fontSize"] = m_originalThemeColors.fontSize;
    origJson["fontWeight"] = m_originalThemeColors.fontWeight;
    origJson["terminalFontFamily"] = m_originalThemeColors.terminalFontFamily;
    origJson["terminalFontSize"] = m_originalThemeColors.terminalFontSize;
    origJson["terminalFontWeight"] = m_originalThemeColors.terminalFontWeight;
    origJson["terminalLineSpacing"] = m_originalThemeColors.terminalLineSpacing;
    origJson["borderRadius"] = m_originalThemeColors.borderRadius;
    origJson["iconTheme"] = m_originalThemeColors.iconTheme;
    origJson["iconColor"] = m_originalThemeColors.iconColor;
    origJson["iconColorMuted"] = m_originalThemeColors.iconColorMuted;
    origJson["iconColorAccent"] = m_originalThemeColors.iconColorAccent;
    origJson["terminalBgColor"] = m_originalThemeColors.terminalBgColor;
    origJson["terminalFgColor"] = m_originalThemeColors.terminalFgColor;
    origJson["terminalCursorColor"] = m_originalThemeColors.terminalCursorColor;
    origJson["terminalCursorShape"] = m_originalThemeColors.terminalCursorShape;
    origJson["terminalCursorBlink"] = m_originalThemeColors.terminalCursorBlink;
    origJson["terminalSelectionBg"] = m_originalThemeColors.terminalSelectionBg;
    origJson["terminalSelectionFg"] = m_originalThemeColors.terminalSelectionFg;
    origJson["ansiBlack"] = m_originalThemeColors.ansiBlack;
    origJson["ansiRed"] = m_originalThemeColors.ansiRed;
    origJson["ansiGreen"] = m_originalThemeColors.ansiGreen;
    origJson["ansiYellow"] = m_originalThemeColors.ansiYellow;
    origJson["ansiBlue"] = m_originalThemeColors.ansiBlue;
    origJson["ansiMagenta"] = m_originalThemeColors.ansiMagenta;
    origJson["ansiCyan"] = m_originalThemeColors.ansiCyan;
    origJson["ansiWhite"] = m_originalThemeColors.ansiWhite;
    origJson["ansiBrightBlack"] = m_originalThemeColors.ansiBrightBlack;
    origJson["ansiBrightRed"] = m_originalThemeColors.ansiBrightRed;
    origJson["ansiBrightGreen"] = m_originalThemeColors.ansiBrightGreen;
    origJson["ansiBrightYellow"] = m_originalThemeColors.ansiBrightYellow;
    origJson["ansiBrightBlue"] = m_originalThemeColors.ansiBrightBlue;
    origJson["ansiBrightMagenta"] = m_originalThemeColors.ansiBrightMagenta;
    origJson["ansiBrightCyan"] = m_originalThemeColors.ansiBrightCyan;
    origJson["ansiBrightWhite"] = m_originalThemeColors.ansiBrightWhite;

    Theme::loadFromJson(origJson);
    emit preferencesApplied();
    reject();
}

} // namespace NiceTerm
