#ifndef NICETERM_THEME_H
#define NICETERM_THEME_H

#include <QString>
#include <QStringList>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QJsonObject>

namespace NiceTerm {

enum class StatusState {
    Connected,
    Connecting,
    Disconnected,
    Idle
};

enum class ThemePreset {
    NiceTermDark,
    ArcDark,
    ArcLight,
    NordDark,
    NordLight,
    SolarizedDark,
    Dracula
};

struct ThemeColors {
    // Surfaces & Backgrounds
    QString bgBase           = "#18181b"; // Main window background
    QString bgSurface        = "#202023"; // Toolbars, panels, cards, inputs
    QString bgElevated       = "#27272a"; // Borders, splitters, group boxes
    QString bgActive         = "#121214"; // Active tab & terminal viewport
    QString bgHeaderActive   = "#1e2430"; // Active pane header
    QString bgHeaderInactive = "#18181b"; // Inactive pane header

    // Typography & Content
    QString textPrimary      = "#ffffff"; // Bright headings / active text
    QString textSecondary    = "#e4e4e7"; // Standard body text
    QString textMuted        = "#a1a1aa"; // Subdued text / captions
    QString textDim          = "#71717a"; // Inactive / disabled text

    // Borders & Dividers
    QString borderDefault    = "#27272a"; // Standard 1px border
    QString borderHeader     = "#27272a"; // Header bottom border
    QString borderActive     = "#3b82f6"; // Active focus border (blue)
    QString borderFocus      = "#3b82f6"; // Focus ring
    QString borderSubtle     = "#3f3f46"; // Input & control border

    // Accents & Buttons
    QString accentBlue       = "#3b82f6"; // Accent blue
    QString accentBlueDark   = "#2563eb"; // Primary button fill
    QString accentBlueHover  = "#1d4ed8"; // Primary button hover
    QString accentBlueLight  = "#93c5fd"; // Accent blue tint

    // Status & Feedback
    QString statusGreen      = "#22c55e"; // Connected / Success
    QString statusYellow     = "#f59e0b"; // Connecting / Warning
    QString statusRed        = "#ef4444"; // Disconnected / Error
    QString statusRedHover   = "#dc2626"; // Close button hover
    QString statusRedPressed = "#991b1b"; // Close button pressed
    QString statusGray       = "#71717a"; // Inactive / Idle

    // Badges & Miscellaneous
    QString badgeTotpBg      = "#1e3a8a";
    QString badgeTotpBorder  = "#3b82f6";
    QString badgeTotpText    = "#93c5fd";

    // Feels (Typography, Geometry & Icon Styling)
    QString fontFamily           = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
    QString fontSize             = "12px";
    QString fontWeight           = "normal"; // "normal", "medium", "bold", "400", "500", "600"
    QString terminalFontFamily   = "Monospace";
    int terminalFontSize         = 11;
    QString terminalFontWeight   = "normal"; // "normal", "bold"
    double terminalLineSpacing   = 1.0;      // 1.0, 1.1, 1.2
    QString borderRadius         = "4px";
    QString iconTheme            = "auto"; // "auto", "light", "dark", "monochrome", "accent"
    QString iconColor            = "#d4d4d8";
    QString iconColorMuted       = "#71717a";
    QString iconColorAccent      = "#3b82f6";

    // Terminal Viewport, Cursor & Selection Colors
    QString terminalBgColor        = "#121214";
    QString terminalFgColor        = "#d4d4d8";
    QString terminalCursorColor    = "#3b82f6";
    QString terminalCursorShape    = "Block";   // "Block", "Bar", "Underline"
    bool    terminalCursorBlink    = true;
    QString terminalSelectionBg    = "#3b82f660"; // Soft blue highlight
    QString terminalSelectionFg    = "";          // Empty = preserve text color

    // Full 16 ANSI Palette Colors
    QString ansiBlack              = "#000000";
    QString ansiRed                = "#cd3131";
    QString ansiGreen              = "#0dbc79";
    QString ansiYellow             = "#e5e510";
    QString ansiBlue               = "#2472c8";
    QString ansiMagenta            = "#bc3fbc";
    QString ansiCyan               = "#11a8cd";
    QString ansiWhite              = "#e5e5e5";
    QString ansiBrightBlack        = "#666666";
    QString ansiBrightRed          = "#f14c4c";
    QString ansiBrightGreen        = "#23d18b";
    QString ansiBrightYellow       = "#f5f543";
    QString ansiBrightBlue         = "#3b8eea";
    QString ansiBrightMagenta      = "#d670d6";
    QString ansiBrightCyan         = "#29b8db";
    QString ansiBrightWhite        = "#ffffff";
};

class Theme {
public:
    // Core theme management
    static const ThemeColors& colors();
    static bool loadTheme(const QString& filePath = QString());
    static bool loadFromJson(const QJsonObject& json);
    static QJsonObject toJson();
    static bool saveTheme(const QString& filePath);
    static QString defaultThemePath();
    static void resetToDefault();

    // Theme Presets
    static ThemeColors getPresetColors(ThemePreset preset);
    static bool applyPreset(ThemePreset preset);
    static bool applyPreset(const QString& presetName);
    static QStringList availablePresets();
    static ThemePreset presetFromString(const QString& name);
    static QString presetToString(ThemePreset preset);

    // Look and feel mutators ("Feels")
    static void setFeels(const QString& fontFamily,
                         const QString& fontSize,
                         const QString& terminalFontFamily,
                         int terminalFontSize,
                         const QString& iconTheme,
                         const QString& borderRadius = QString());
    static void setFontFamily(const QString& family);
    static void setFontSize(const QString& size);
    static void setFontWeight(const QString& weight);
    static void setTerminalFont(const QString& family, int size);
    static void setTerminalLineSpacing(double spacing);
    static void setIconTheme(const QString& theme, const QString& baseColor = QString());
    static void setBorderRadius(const QString& radius);

    // Dynamic resolution for UI & icons
    static QString resolveGuiFontFamily(const QString& candidateList = QString());
    static QColor defaultIconColor();
    static QColor defaultIconColorMuted();
    static QColor defaultIconColorAccent();
    static QFont defaultTerminalFont();
    static QFont defaultGuiFont();
    static bool isDarkTheme();

    // Terminal specific resolution
    static QRgb ansiColor(int index);
    static QString ansiColorHex(int index);
    static QColor terminalBgColor();
    static QColor terminalFgColor();
    static QColor terminalCursorColor();
    static QColor terminalSelectionColor();
    static QString terminalCursorShape();
    static bool terminalCursorBlink();

    // Terminal color mutators
    static void setTerminalColors(const QString& bg, const QString& fg, const QString& cursor,
                                  const QString& selection, const QString& shape = QString(),
                                  int blink = -1);
    static void setAnsiColor(int index, const QString& hexColor);

    // Global Root Application Stylesheet
    static QString getDarkStyleSheet();
    static QString getStyleSheet(); // Alias for getDarkStyleSheet()
    static QPalette buildPalette();

    // Specific GUI Element Stylesheets
    static QString statusDotStyle(StatusState state);
    static QString paneHeaderStyle(bool active);
    static QString paneBorderStyle(bool active);
    static QString paneTitleStyle(bool active = true);
    static QString paneLogBadgeStyle();
    static QString headerIconButtonStyle();
    static QString paneReconnectButtonStyle();
    static QString paneCloseButtonStyle();
    static QString tabCloseButtonStyle();
    static QString newTabButtonStyle();
    static QString navigatorTitleStyle();
    static QString statusBarLabelStyle();
    static QString statusBarMutedStyle();
    static QString statusBarRecordingStyle(bool isRecording);
    static QString authDialogTitleStyle();
    static QString authDialogHostStyle();
    static QString authDialogPromptStyle();
    static QString authDialogCodeEditStyle();
    static QString authDialogTotpButtonStyle();
    static QString authDialogOkButtonStyle();
    static QString sessionDialogTotpPreviewStyle(bool isValid);
};

} // namespace NiceTerm

#endif // NICETERM_THEME_H
