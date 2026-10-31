#ifndef NICETERM_THEME_H
#define NICETERM_THEME_H

#include <QString>
#include <QColor>

namespace NiceTerm {

enum class StatusState {
    Connected,
    Connecting,
    Disconnected,
    Idle
};

class Theme {
public:
    // Core Color Constants (Dark Modern Charcoal/Zinc Palette)
    static constexpr const char* BgBase           = "#18181b"; // Main window background
    static constexpr const char* BgSurface        = "#202023"; // Toolbars, tabs inactive, menus, cards
    static constexpr const char* BgElevated       = "#27272a"; // Borders, hover states, splitters
    static constexpr const char* BgActive         = "#121214"; // Active tab & terminal viewport background
    static constexpr const char* BgHeaderActive   = "#1e2430"; // Refined modern active pane header
    static constexpr const char* BgHeaderInactive = "#18181b"; // Inactive pane header

    static constexpr const char* TextPrimary      = "#ffffff"; // Bright text
    static constexpr const char* TextSecondary    = "#e4e4e7"; // Normal text
    static constexpr const char* TextMuted        = "#a1a1aa"; // Subdued text
    static constexpr const char* TextDim          = "#71717a"; // Inactive/disabled text

    static constexpr const char* BorderDefault    = "#27272a"; // 1px borders
    static constexpr const char* BorderHeader     = "#27272a"; // Header bottom border
    static constexpr const char* BorderActive     = "#3b82f6"; // Active focus border (modern blue)
    static constexpr const char* BorderFocus      = "#3b82f6"; // Focus ring blue

    static constexpr const char* AccentBlue       = "#3b82f6";
    static constexpr const char* AccentBlueDark   = "#2563eb";
    static constexpr const char* AccentBlueLight  = "#93c5fd";

    static constexpr const char* StatusGreen      = "#22c55e"; // Connected / Running
    static constexpr const char* StatusYellow     = "#f59e0b"; // Connecting / Warning
    static constexpr const char* StatusRed        = "#ef4444"; // Disconnected / Error
    static constexpr const char* StatusRedHover   = "#dc2626"; // Close button hover
    static constexpr const char* StatusRedPressed = "#991b1b"; // Close button pressed
    static constexpr const char* StatusGray       = "#71717a"; // Inactive / Idle

    static constexpr const char* BadgeTotpBg      = "#1e3a8a"; // 2FA badge background
    static constexpr const char* BadgeTotpBorder  = "#3b82f6";
    static constexpr const char* BadgeTotpText    = "#93c5fd";

    // Global Root Application Stylesheet
    static QString getDarkStyleSheet();

    // Specific GUI Element Stylesheets
    static QString statusDotStyle(StatusState state);
    static QString paneHeaderStyle(bool active);
    static QString paneBorderStyle(bool active);
    static QString paneTitleStyle();
    static QString paneIconStyle();
    static QString paneLogBadgeStyle();
    static QString paneTotpButtonStyle();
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
