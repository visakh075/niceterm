#include "Theme.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QCoreApplication>

namespace NiceTerm {

static ThemeColors s_colors;

const ThemeColors& Theme::colors() {
    return s_colors;
}

QString Theme::defaultThemePath() {
    QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (configDir.isEmpty()) {
        configDir = QDir::homePath() + "/.config/niceterm";
    }
    return configDir + "/theme.json";
}

bool Theme::loadTheme(const QString& filePath) {
    QString targetPath = filePath;

    if (targetPath.isEmpty()) {
        // Search default locations in priority order
        const QString candidates[] = {
            defaultThemePath(),
            QCoreApplication::applicationDirPath() + "/theme.json",
            QDir::currentPath() + "/theme.json"
        };
        for (const auto& path : candidates) {
            if (QFileInfo::exists(path)) {
                targetPath = path;
                break;
            }
        }
    }

    // If no custom theme file is present, retain default stubbed palette
    if (targetPath.isEmpty() || !QFileInfo::exists(targetPath)) {
        return false;
    }

    QFile file(targetPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    return loadFromJson(doc.object());
}

bool Theme::loadFromJson(const QJsonObject& json) {
    auto readColor = [&json](const QString& key, QString& target) {
        if (json.contains(key) && json[key].isString()) {
            QString val = json[key].toString().trimmed();
            if (!val.isEmpty()) {
                target = val;
            }
        }
    };

    // Surfaces & Backgrounds
    readColor("bgBase", s_colors.bgBase);
    readColor("bgSurface", s_colors.bgSurface);
    readColor("bgElevated", s_colors.bgElevated);
    readColor("bgActive", s_colors.bgActive);
    readColor("bgHeaderActive", s_colors.bgHeaderActive);
    readColor("bgHeaderInactive", s_colors.bgHeaderInactive);

    // Typography
    readColor("textPrimary", s_colors.textPrimary);
    readColor("textSecondary", s_colors.textSecondary);
    readColor("textMuted", s_colors.textMuted);
    readColor("textDim", s_colors.textDim);

    // Borders
    readColor("borderDefault", s_colors.borderDefault);
    readColor("borderHeader", s_colors.borderHeader);
    readColor("borderActive", s_colors.borderActive);
    readColor("borderFocus", s_colors.borderFocus);
    readColor("borderSubtle", s_colors.borderSubtle);

    // Accents & Buttons
    readColor("accentBlue", s_colors.accentBlue);
    readColor("accentBlueDark", s_colors.accentBlueDark);
    readColor("accentBlueHover", s_colors.accentBlueHover);
    readColor("accentBlueLight", s_colors.accentBlueLight);

    // Status
    readColor("statusGreen", s_colors.statusGreen);
    readColor("statusYellow", s_colors.statusYellow);
    readColor("statusRed", s_colors.statusRed);
    readColor("statusRedHover", s_colors.statusRedHover);
    readColor("statusRedPressed", s_colors.statusRedPressed);
    readColor("statusGray", s_colors.statusGray);

    // Badges
    readColor("badgeTotpBg", s_colors.badgeTotpBg);
    readColor("badgeTotpBorder", s_colors.badgeTotpBorder);
    readColor("badgeTotpText", s_colors.badgeTotpText);

    return true;
}

QJsonObject Theme::toJson() {
    QJsonObject json;

    json["bgBase"] = s_colors.bgBase;
    json["bgSurface"] = s_colors.bgSurface;
    json["bgElevated"] = s_colors.bgElevated;
    json["bgActive"] = s_colors.bgActive;
    json["bgHeaderActive"] = s_colors.bgHeaderActive;
    json["bgHeaderInactive"] = s_colors.bgHeaderInactive;

    json["textPrimary"] = s_colors.textPrimary;
    json["textSecondary"] = s_colors.textSecondary;
    json["textMuted"] = s_colors.textMuted;
    json["textDim"] = s_colors.textDim;

    json["borderDefault"] = s_colors.borderDefault;
    json["borderHeader"] = s_colors.borderHeader;
    json["borderActive"] = s_colors.borderActive;
    json["borderFocus"] = s_colors.borderFocus;
    json["borderSubtle"] = s_colors.borderSubtle;

    json["accentBlue"] = s_colors.accentBlue;
    json["accentBlueDark"] = s_colors.accentBlueDark;
    json["accentBlueHover"] = s_colors.accentBlueHover;
    json["accentBlueLight"] = s_colors.accentBlueLight;

    json["statusGreen"] = s_colors.statusGreen;
    json["statusYellow"] = s_colors.statusYellow;
    json["statusRed"] = s_colors.statusRed;
    json["statusRedHover"] = s_colors.statusRedHover;
    json["statusRedPressed"] = s_colors.statusRedPressed;
    json["statusGray"] = s_colors.statusGray;

    json["badgeTotpBg"] = s_colors.badgeTotpBg;
    json["badgeTotpBorder"] = s_colors.badgeTotpBorder;
    json["badgeTotpText"] = s_colors.badgeTotpText;

    return json;
}

bool Theme::saveTheme(const QString& filePath) {
    QString targetPath = filePath.isEmpty() ? defaultThemePath() : filePath;
    QFileInfo fi(targetPath);
    QDir dir = fi.dir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    QFile file(targetPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return false;
    }

    QJsonDocument doc(toJson());
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

void Theme::resetToDefault() {
    s_colors = ThemeColors();
}

QString Theme::getDarkStyleSheet() {
    const auto& c = s_colors;
    return QString(R"(
        QMainWindow, QDialog {
            background-color: %1;
            color: %2;
        }
        QWidget {
            color: %2;
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
            font-size: 12px;
        }
        QLabel {
            background: transparent;
            background-color: transparent;
            color: %2;
        }

        /* PushButtons & Dialog Buttons */
        QPushButton {
            background-color: %3;
            color: %2;
            border: 1px solid %4;
            border-radius: 4px;
            padding: 5px 14px;
            font-size: 11px;
            font-weight: 500;
            min-height: 18px;
        }
        QPushButton:hover {
            background-color: %4;
            color: %5;
            border-color: #52525b;
        }
        QPushButton:pressed {
            background-color: %1;
        }
        QPushButton:disabled {
            background-color: %3;
            color: %6;
            border-color: %7;
        }
        QPushButton:default, QPushButton#primaryButton {
            background-color: %8;
            color: #ffffff;
            border: 1px solid %9;
            font-weight: 600;
        }
        QPushButton:default:hover, QPushButton#primaryButton:hover {
            background-color: %10;
            border-color: %9;
        }
        QPushButton:default:pressed, QPushButton#primaryButton:pressed {
            background-color: #1e3a8a;
        }

        /* ComboBox Dropdowns */
        QComboBox {
            background-color: %11;
            color: %2;
            border: 1px solid %4;
            border-radius: 4px;
            padding: 4px 8px;
            font-size: 11px;
            min-height: 18px;
        }
        QComboBox:hover {
            border-color: #52525b;
        }
        QComboBox:focus {
            border-color: %9;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 20px;
            border-left: 1px solid %7;
            border-top-right-radius: 4px;
            border-bottom-right-radius: 4px;
        }
        QComboBox QAbstractItemView {
            background-color: %11;
            color: %2;
            border: 1px solid %4;
            selection-background-color: %8;
            selection-color: #ffffff;
            outline: none;
            padding: 2px;
        }

        /* SpinBoxes */
        QSpinBox {
            background-color: %11;
            color: %2;
            border: 1px solid %4;
            border-radius: 4px;
            padding: 4px 8px;
            font-size: 11px;
            min-height: 18px;
        }
        QSpinBox:hover {
            border-color: #52525b;
        }
        QSpinBox:focus {
            border-color: %9;
        }
        QSpinBox::up-button, QSpinBox::down-button {
            background-color: %3;
            border: none;
            width: 16px;
        }
        QSpinBox::up-button:hover, QSpinBox::down-button:hover {
            background-color: %4;
        }

        /* Group Boxes */
        QGroupBox {
            background-color: transparent;
            border: 1px solid %7;
            border-radius: 6px;
            margin-top: 14px;
            padding: 14px 10px 10px 10px;
            font-size: 11px;
            font-weight: 600;
            color: %5;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            left: 10px;
            padding: 0 4px;
            color: %12;
            font-size: 11px;
            font-weight: bold;
        }

        /* CheckBoxes */
        QCheckBox {
            color: %2;
            spacing: 6px;
            font-size: 11px;
        }
        QCheckBox::indicator {
            width: 14px;
            height: 14px;
            border: 1px solid %4;
            border-radius: 3px;
            background-color: %11;
        }
        QCheckBox::indicator:hover {
            border-color: %9;
        }
        QCheckBox::indicator:checked {
            background-color: %8;
            border-color: %9;
        }

        /* Menu Bar & Menus */
        QMenuBar {
            background-color: %1;
            color: %12;
            border-bottom: 1px solid %7;
            padding: 2px 6px;
            font-size: 12px;
        }
        QMenuBar::item {
            padding: 4px 8px;
            border-radius: 4px;
            background: transparent;
        }
        QMenuBar::item:selected {
            background-color: %7;
            color: #ffffff;
        }
        QMenu {
            background-color: %11;
            color: %2;
            border: 1px solid %4;
            border-radius: 6px;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 24px 6px 12px;
            border-radius: 4px;
        }
        QMenu::item:selected {
            background-color: %8;
            color: #ffffff;
        }
        QMenu::separator {
            height: 1px;
            background-color: %7;
            margin: 4px 0;
        }

        /* ToolBar & ToolButtons */
        QToolBar {
            background-color: %1;
            border-bottom: 1px solid %7;
            spacing: 4px;
            padding: 2px 6px;
        }
        QToolBar::separator {
            width: 1px;
            background-color: %7;
            margin: 4px 6px;
        }
        QToolButton {
            background-color: transparent;
            color: %2;
            border: none;
            border-radius: 4px;
            padding: 4px;
        }
        QToolButton:hover {
            background-color: rgba(255, 255, 255, 0.08);
        }
        QToolButton:pressed {
            background-color: rgba(255, 255, 255, 0.16);
        }
        QToolButton::menu-indicator {
            image: none;
        }

        /* QTabWidget & QTabBar Styling */
        QTabWidget {
            background-color: %1;
        }
        QTabWidget::pane {
            border: 1px solid %7;
            background-color: %13;
            top: -1px;
        }
        QTabWidget::tab-bar {
            left: 0px;
        }
        QTabBar {
            background-color: %1;
            qproperty-drawBase: 0;
            border: none;
        }
        QTabBar::tab {
            background-color: %11;
            color: %12;
            border: 1px solid %7;
            border-bottom: 1px solid %7;
            padding: 6px 14px 6px 12px;
            border-top-left-radius: 4px;
            border-top-right-radius: 4px;
            margin-right: 2px;
            font-size: 11px;
            font-weight: 500;
        }
        QTabBar::tab:selected {
            background-color: %13;
            color: #ffffff;
            border: 1px solid %7;
            border-top: 2px solid %9;
            border-bottom: 1px solid %13;
        }
        QTabBar::tab:hover:!selected {
            background-color: %7;
            color: %2;
        }
        QTabBar::close-button {
            subcontrol-position: right;
            margin: 2px;
            padding: 1px;
            border-radius: 3px;
        }
        QTabBar::close-button:hover {
            background-color: #dc2626;
        }
        QTabBar::close-button:pressed {
            background-color: #991b1b;
        }

        /* Splitters & Docks */
        QSplitter::handle {
            background-color: %7;
        }
        QSplitter::handle:hover {
            background-color: %9;
        }
        QDockWidget {
            titlebar-close-icon: none;
            titlebar-normal-icon: none;
            color: %12;
            font-size: 11px;
            font-weight: bold;
        }
        QDockWidget::title {
            background-color: %1;
            border-bottom: 1px solid %7;
            padding: 6px 8px;
            letter-spacing: 0.5px;
        }

        /* Trees & Lists */
        QTreeWidget, QListWidget {
            background-color: %1;
            color: #d4d4d8;
            border: 1px solid %7;
            border-radius: 4px;
            outline: none;
        }
        QTreeWidget::item, QListWidget::item {
            padding: 4px 2px;
            border-radius: 4px;
        }
        QTreeWidget::item:hover, QListWidget::item:hover {
            background-color: rgba(255, 255, 255, 0.04);
        }
        QTreeWidget::item:selected, QListWidget::item:selected {
            background-color: %7;
            color: #ffffff;
        }

        /* LineEdit, TextEdit */
        QLineEdit, QTextEdit, QPlainTextEdit {
            background-color: %11;
            color: #f4f4f5;
            border: 1px solid %4;
            border-radius: 4px;
            padding: 4px 8px;
            font-size: 11px;
        }
        QLineEdit:focus, QTextEdit:focus, QPlainTextEdit:focus {
            border-color: %9;
        }

        /* Dialog Button Box */
        QDialogButtonBox {
            border-top: 1px solid %7;
            padding-top: 10px;
        }

        /* Status Bar */
        QStatusBar {
            background-color: %1;
            color: %12;
            border-top: 1px solid %7;
            font-size: 11px;
        }

        /* Scrollbars */
        QScrollBar:vertical {
            background: %1;
            width: 8px;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: %4;
            min-height: 20px;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical:hover {
            background: #52525b;
        }
        QScrollBar:horizontal {
            background: %1;
            height: 8px;
            margin: 0;
        }
        QScrollBar::handle:horizontal {
            background: %4;
            min-width: 20px;
            border-radius: 4px;
        }
        QScrollBar::handle:horizontal:hover {
            background: #52525b;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            height: 0px;
            width: 0px;
        }
    )")
    .arg(c.bgBase)            // %1
    .arg(c.textSecondary)     // %2
    .arg(c.bgElevated)        // %3
    .arg(c.borderSubtle)      // %4
    .arg(c.textPrimary)       // %5
    .arg(c.textDim)           // %6
    .arg(c.borderDefault)     // %7
    .arg(c.accentBlueDark)    // %8
    .arg(c.accentBlue)        // %9
    .arg(c.accentBlueHover)   // %10
    .arg(c.bgSurface)         // %11
    .arg(c.textMuted)         // %12
    .arg(c.bgActive);         // %13
}

QString Theme::statusDotStyle(StatusState state) {
    const auto& c = s_colors;
    switch (state) {
    case StatusState::Connected:
        return QString("background-color: %1; border-radius: 4px;").arg(c.statusGreen);
    case StatusState::Connecting:
        return QString("background-color: %1; border-radius: 4px;").arg(c.statusYellow);
    case StatusState::Disconnected:
        return QString("background-color: %1; border-radius: 4px;").arg(c.statusRed);
    case StatusState::Idle:
    default:
        return QString("background-color: %1; border-radius: 4px;").arg(c.statusGray);
    }
}

QString Theme::paneHeaderStyle(bool active) {
    const auto& c = s_colors;
    if (active) {
        return QString(
            "QWidget#paneHeader {"
            "  background-color: %1;"
            "  border-bottom: 1px solid %2;"
            "}"
            "QWidget#paneHeader QLabel {"
            "  background: transparent;"
            "  background-color: transparent;"
            "  border: none;"
            "}"
            "QWidget#paneHeader QLabel#paneTitle {"
            "  background: transparent;"
            "  background-color: transparent;"
            "  font-size: 11px;"
            "  font-weight: 600;"
            "  color: %3;"
            "}"
        ).arg(c.bgHeaderActive, c.borderActive, c.textPrimary);
    } else {
        return QString(
            "QWidget#paneHeader {"
            "  background-color: %1;"
            "  border-bottom: 1px solid %2;"
            "}"
            "QWidget#paneHeader QLabel {"
            "  background: transparent;"
            "  background-color: transparent;"
            "  border: none;"
            "}"
            "QWidget#paneHeader QLabel#paneTitle {"
            "  background: transparent;"
            "  background-color: transparent;"
            "  font-size: 11px;"
            "  font-weight: 500;"
            "  color: %3;"
            "}"
        ).arg(c.bgHeaderInactive, c.borderHeader, c.textMuted);
    }
}

QString Theme::paneBorderStyle(bool active) {
    const auto& c = s_colors;
    if (active) {
        return QString("NiceTerm--TerminalPane, QWidget#terminalPane { border: 1px solid %1; border-radius: 4px; }")
            .arg(c.borderActive);
    } else {
        return QString("NiceTerm--TerminalPane, QWidget#terminalPane { border: 1px solid %1; border-radius: 4px; }")
            .arg(c.borderDefault);
    }
}

QString Theme::paneTitleStyle() {
    return QString("background: transparent; background-color: transparent; font-size: 11px; font-weight: 600; color: %1;")
        .arg(s_colors.textPrimary);
}

QString Theme::paneLogBadgeStyle() {
    return QString("background-color: %1; color: white; border-radius: 3px; padding: 1px 4px; font-size: 9px; font-weight: bold;")
        .arg(s_colors.statusRedHover);
}

QString Theme::headerIconButtonStyle() {
    return "QToolButton { border: none; background: transparent; border-radius: 3px; padding: 2px; }"
           "QToolButton:hover { background-color: rgba(255, 255, 255, 0.12); }"
           "QToolButton:pressed { background-color: rgba(255, 255, 255, 0.2); }";
}

QString Theme::paneCloseButtonStyle() {
    return QString(
        "QToolButton#paneCloseButton { border: none; background: transparent; border-radius: 3px; padding: 2px; }"
        "QToolButton#paneCloseButton:hover { background-color: %1; color: #ffffff; }"
        "QToolButton#paneCloseButton:pressed { background-color: %2; }"
    ).arg(s_colors.statusRedHover, s_colors.statusRedPressed);
}

QString Theme::tabCloseButtonStyle() {
    return QString(
        "QToolButton#tabCloseButton { border: none; background: transparent; border-radius: 3px; padding: 2px; margin-left: 4px; }"
        "QToolButton#tabCloseButton:hover { background-color: %1; color: #ffffff; }"
        "QToolButton#tabCloseButton:pressed { background-color: %2; }"
    ).arg(s_colors.statusRedHover, s_colors.statusRedPressed);
}

QString Theme::newTabButtonStyle() {
    return "QToolButton { border: none; background: transparent; border-radius: 3px; margin: 2px; }"
           "QToolButton:hover { background-color: rgba(255, 255, 255, 0.12); }";
}

QString Theme::navigatorTitleStyle() {
    return QString("font-size: 11px; font-weight: bold; color: %1; letter-spacing: 0.5px;").arg(s_colors.textMuted);
}

QString Theme::statusBarLabelStyle() {
    return QString("color: %1; font-size: 11px;").arg(s_colors.textSecondary);
}

QString Theme::statusBarMutedStyle() {
    return QString("color: %1; font-size: 11px; padding: 0 8px;").arg(s_colors.textMuted);
}

QString Theme::statusBarRecordingStyle(bool isRecording) {
    if (isRecording) {
        return QString("color: %1; font-weight: bold; font-size: 11px; padding: 0 8px;").arg(s_colors.statusRed);
    } else {
        return QString("color: %1; font-size: 11px; padding: 0 8px;").arg(s_colors.textMuted);
    }
}

QString Theme::authDialogTitleStyle() {
    return QString("font-size: 14px; font-weight: bold; color: %1;").arg(s_colors.textPrimary);
}

QString Theme::authDialogHostStyle() {
    return QString("font-size: 11px; color: %1;").arg(s_colors.textMuted);
}

QString Theme::authDialogPromptStyle() {
    return QString("font-size: 12px; color: %1;").arg(s_colors.textSecondary);
}

QString Theme::authDialogCodeEditStyle() {
    return QString("font-size: 15px; font-weight: bold; padding: 8px 12px; letter-spacing: 2px; border: 1px solid %1; border-radius: 4px; background: %2; color: #ffffff;")
        .arg(s_colors.borderFocus, s_colors.bgSurface);
}

QString Theme::authDialogTotpButtonStyle() {
    return QString("background-color: %1; color: white; padding: 6px 12px; font-weight: bold; border-radius: 4px;").arg(s_colors.accentBlueDark);
}

QString Theme::authDialogOkButtonStyle() {
    return QString("background-color: %1; color: white; font-weight: bold; padding: 6px 16px; border-radius: 4px;").arg(s_colors.statusGreen);
}

QString Theme::sessionDialogTotpPreviewStyle(bool isValid) {
    return isValid ? "font-weight: bold; color: #4ade80;" : QString("color: %1;").arg(s_colors.statusRed);
}

} // namespace NiceTerm
