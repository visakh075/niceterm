#ifndef NICETERM_THEME_H
#define NICETERM_THEME_H

#include <QString>
#include <QColor>
#include <QJsonObject>

namespace NiceTerm {

enum class StatusState {
    Connected,
    Connecting,
    Disconnected,
    Idle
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

    // Global Root Application Stylesheet
    static QString getDarkStyleSheet();

    // Specific GUI Element Stylesheets
    static QString statusDotStyle(StatusState state);
    static QString paneHeaderStyle(bool active);
    static QString paneBorderStyle(bool active);
    static QString paneTitleStyle();
    static QString paneLogBadgeStyle();
    static QString headerIconButtonStyle();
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
