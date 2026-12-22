#include "Theme.h"
#include "../core/AppConfig.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QFontDatabase>

namespace NiceTerm {

static ThemeColors s_colors;

const ThemeColors& Theme::colors() {
    return s_colors;
}

QString Theme::defaultThemePath() {
    QString configDir = AppConfig::defaultDirectory();
    return configDir + "/theme.json";
}

ThemeColors Theme::getPresetColors(ThemePreset preset) {
    ThemeColors c;
    switch (preset) {
    case ThemePreset::NiceTermDark:
        // Default modern dark zinc/charcoal
        return c;

    case ThemePreset::ArcDark:
        c.bgBase           = "#2f343f";
        c.bgSurface        = "#383c4a";
        c.bgElevated       = "#404552";
        c.bgActive         = "#262b33";
        c.bgHeaderActive   = "#353945";
        c.bgHeaderInactive = "#2f343f";

        c.textPrimary      = "#ffffff";
        c.textSecondary    = "#d3dae3";
        c.textMuted        = "#8b95a5";
        c.textDim          = "#687182";

        c.borderDefault    = "#383c4a";
        c.borderHeader     = "#2b303b";
        c.borderActive     = "#5294e2";
        c.borderFocus      = "#5294e2";
        c.borderSubtle     = "#4b5162";

        c.accentBlue       = "#5294e2";
        c.accentBlueDark   = "#4080d0";
        c.accentBlueHover  = "#5dade2";
        c.accentBlueLight  = "#a4c7f0";

        c.statusGreen      = "#52bf90";
        c.statusYellow     = "#ebcb8b";
        c.statusRed        = "#e05561";
        c.statusRedHover   = "#d04551";
        c.statusRedPressed = "#a0303b";
        c.statusGray       = "#7c828d";

        c.badgeTotpBg      = "#2b384e";
        c.badgeTotpBorder  = "#5294e2";
        c.badgeTotpText    = "#a4c7f0";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#c1c8d1";
        c.iconColorMuted     = "#8b95a5";
        c.iconColorAccent    = "#5294e2";

        c.terminalBgColor    = "#262b33";
        c.terminalFgColor    = "#d3dae3";
        c.terminalCursorColor = "#5294e2";
        c.terminalSelectionBg = "#5294e260";
        c.ansiBlue           = "#5294e2";
        c.ansiBrightBlue     = "#5dade2";
        return c;

    case ThemePreset::ArcLight:
        c.bgBase           = "#f5f6f7";
        c.bgSurface        = "#ffffff";
        c.bgElevated       = "#e7e8eb";
        c.bgActive         = "#ffffff";
        c.bgHeaderActive   = "#ebecee";
        c.bgHeaderInactive = "#f5f6f7";

        c.textPrimary      = "#2f343f";
        c.textSecondary    = "#383c4a";
        c.textMuted        = "#6e7582";
        c.textDim          = "#9da5b4";

        c.borderDefault    = "#dcdfe3";
        c.borderHeader     = "#cfd2d7";
        c.borderActive     = "#5294e2";
        c.borderFocus      = "#5294e2";
        c.borderSubtle     = "#cfd2d7";

        c.accentBlue       = "#5294e2";
        c.accentBlueDark   = "#4080d0";
        c.accentBlueHover  = "#3875c5";
        c.accentBlueLight  = "#8fbff7";

        c.statusGreen      = "#38a169";
        c.statusYellow     = "#d69e2e";
        c.statusRed        = "#e53e3e";
        c.statusRedHover   = "#c53030";
        c.statusRedPressed = "#9b2c2c";
        c.statusGray       = "#a0aec0";

        c.badgeTotpBg      = "#e1eefa";
        c.badgeTotpBorder  = "#5294e2";
        c.badgeTotpText    = "#2b6cb0";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#5c616c";
        c.iconColorMuted     = "#9da5b4";
        c.iconColorAccent    = "#5294e2";

        c.terminalBgColor    = "#ffffff";
        c.terminalFgColor    = "#2f343f";
        c.terminalCursorColor = "#5294e2";
        c.terminalSelectionBg = "#5294e250";
        c.ansiBlack          = "#2f343f";
        c.ansiWhite          = "#8b95a5";
        c.ansiBrightWhite    = "#383c4a";
        return c;

    case ThemePreset::NordDark:
        c.bgBase           = "#2e3440"; // nord0
        c.bgSurface        = "#3b4252"; // nord1
        c.bgElevated       = "#434c5e"; // nord2
        c.bgActive         = "#242933";
        c.bgHeaderActive   = "#384151";
        c.bgHeaderInactive = "#2e3440";

        c.textPrimary      = "#eceff4"; // nord6
        c.textSecondary    = "#e5e9f0"; // nord5
        c.textMuted        = "#d8dee9"; // nord4
        c.textDim          = "#4c566a"; // nord3

        c.borderDefault    = "#3b4252";
        c.borderHeader     = "#3b4252";
        c.borderActive     = "#88c0d0"; // nord8
        c.borderFocus      = "#81a1c1"; // nord9
        c.borderSubtle     = "#434c5e";

        c.accentBlue       = "#88c0d0"; // nord8
        c.accentBlueDark   = "#5e81ac"; // nord10
        c.accentBlueHover  = "#81a1c1"; // nord9
        c.accentBlueLight  = "#8fbcbb"; // nord7

        c.statusGreen      = "#a3be8c"; // nord14
        c.statusYellow     = "#ebcb8b"; // nord13
        c.statusRed        = "#bf616a"; // nord11
        c.statusRedHover   = "#ab4f58";
        c.statusRedPressed = "#8c3941";
        c.statusGray       = "#4c566a";

        c.badgeTotpBg      = "#3b4a5e";
        c.badgeTotpBorder  = "#88c0d0";
        c.badgeTotpText    = "#eceff4";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#d8dee9";
        c.iconColorMuted     = "#4c566a";
        c.iconColorAccent    = "#88c0d0";

        c.terminalBgColor    = "#242933";
        c.terminalFgColor    = "#eceff4";
        c.terminalCursorColor = "#88c0d0";
        c.terminalSelectionBg = "#88c0d050";
        c.ansiBlack          = "#3b4252";
        c.ansiRed            = "#bf616a";
        c.ansiGreen          = "#a3be8c";
        c.ansiYellow         = "#ebcb8b";
        c.ansiBlue           = "#81a1c1";
        c.ansiMagenta        = "#b48ead";
        c.ansiCyan           = "#88c0d0";
        c.ansiWhite          = "#e5e9f0";
        c.ansiBrightBlack    = "#4c566a";
        c.ansiBrightRed      = "#d08770";
        c.ansiBrightGreen    = "#a3be8c";
        c.ansiBrightYellow   = "#ebcb8b";
        c.ansiBrightBlue     = "#81a1c1";
        c.ansiBrightMagenta  = "#b48ead";
        c.ansiBrightCyan     = "#8fbcbb";
        c.ansiBrightWhite    = "#eceff4";
        return c;

    case ThemePreset::NordLight:
        c.bgBase           = "#eceff4"; // nord6
        c.bgSurface        = "#ffffff";
        c.bgElevated       = "#e5e9f0"; // nord5
        c.bgActive         = "#ffffff";
        c.bgHeaderActive   = "#e5e9f0";
        c.bgHeaderInactive = "#eceff4";

        c.textPrimary      = "#2e3440"; // nord0
        c.textSecondary    = "#3b4252"; // nord1
        c.textMuted        = "#4c566a"; // nord3
        c.textDim          = "#9aa2b1";

        c.borderDefault    = "#d8dee9"; // nord4
        c.borderHeader     = "#d8dee9";
        c.borderActive     = "#5e81ac"; // nord10
        c.borderFocus      = "#81a1c1"; // nord9
        c.borderSubtle     = "#c2c9d6";

        c.accentBlue       = "#5e81ac"; // nord10
        c.accentBlueDark   = "#4c6f99";
        c.accentBlueHover  = "#81a1c1"; // nord9
        c.accentBlueLight  = "#88c0d0"; // nord8

        c.statusGreen      = "#a3be8c"; // nord14
        c.statusYellow     = "#d08770"; // nord12
        c.statusRed        = "#bf616a"; // nord11
        c.statusRedHover   = "#ab4f58";
        c.statusRedPressed = "#8c3941";
        c.statusGray       = "#9aa2b1";

        c.badgeTotpBg      = "#e5eef7";
        c.badgeTotpBorder  = "#5e81ac";
        c.badgeTotpText    = "#2e3440";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#3b4252";
        c.iconColorMuted     = "#4c566a";
        c.iconColorAccent    = "#5e81ac";

        c.terminalBgColor    = "#ffffff";
        c.terminalFgColor    = "#2e3440";
        c.terminalCursorColor = "#5e81ac";
        c.terminalSelectionBg = "#5e81ac50";
        return c;

    case ThemePreset::SolarizedDark:
        c.bgBase           = "#002b36";
        c.bgSurface        = "#073642";
        c.bgElevated       = "#094352";
        c.bgActive         = "#00212b";
        c.bgHeaderActive   = "#073642";
        c.bgHeaderInactive = "#002b36";

        c.textPrimary      = "#fdf6e3";
        c.textSecondary    = "#93a1a1";
        c.textMuted        = "#657b83";
        c.textDim          = "#586e75";

        c.borderDefault    = "#073642";
        c.borderHeader     = "#073642";
        c.borderActive     = "#268bd2";
        c.borderFocus      = "#268bd2";
        c.borderSubtle     = "#0b4f60";

        c.accentBlue       = "#268bd2";
        c.accentBlueDark   = "#1f70a9";
        c.accentBlueHover  = "#2aa198";
        c.accentBlueLight  = "#6c71c4";

        c.statusGreen      = "#859900";
        c.statusYellow     = "#b58900";
        c.statusRed        = "#dc322f";
        c.statusRedHover   = "#cb4b16";
        c.statusRedPressed = "#990000";
        c.statusGray       = "#586e75";

        c.badgeTotpBg      = "#073642";
        c.badgeTotpBorder  = "#268bd2";
        c.badgeTotpText    = "#93a1a1";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#93a1a1";
        c.iconColorMuted     = "#586e75";
        c.iconColorAccent    = "#268bd2";

        c.terminalBgColor    = "#002b36";
        c.terminalFgColor    = "#839496";
        c.terminalCursorColor = "#268bd2";
        c.terminalSelectionBg = "#073642";

        c.ansiBlack          = "#073642";
        c.ansiRed            = "#dc322f";
        c.ansiGreen          = "#859900";
        c.ansiYellow         = "#b58900";
        c.ansiBlue           = "#268bd2";
        c.ansiMagenta        = "#d33682";
        c.ansiCyan           = "#2aa198";
        c.ansiWhite          = "#eee8d5";
        c.ansiBrightBlack    = "#002b36";
        c.ansiBrightRed      = "#cb4b16";
        c.ansiBrightGreen    = "#586e75";
        c.ansiBrightYellow   = "#657b83";
        c.ansiBrightBlue     = "#839496";
        c.ansiBrightMagenta  = "#6c71c4";
        c.ansiBrightCyan     = "#93a1a1";
        c.ansiBrightWhite    = "#fdf6e3";
        return c;

    case ThemePreset::Dracula:
        c.bgBase           = "#21222c";
        c.bgSurface        = "#282a36";
        c.bgElevated       = "#343746";
        c.bgActive         = "#191a21";
        c.bgHeaderActive   = "#282a36";
        c.bgHeaderInactive = "#21222c";

        c.textPrimary      = "#f8f8f2";
        c.textSecondary    = "#e2e2dc";
        c.textMuted        = "#6272a4";
        c.textDim          = "#44475a";

        c.borderDefault    = "#282a36";
        c.borderHeader     = "#282a36";
        c.borderActive     = "#bd93f9";
        c.borderFocus      = "#bd93f9";
        c.borderSubtle     = "#44475a";

        c.accentBlue       = "#bd93f9";
        c.accentBlueDark   = "#9872d4";
        c.accentBlueHover  = "#ff79c6";
        c.accentBlueLight  = "#8be9fd";

        c.statusGreen      = "#50fa7b";
        c.statusYellow     = "#f1fa8c";
        c.statusRed        = "#ff5555";
        c.statusRedHover   = "#ff6e6e";
        c.statusRedPressed = "#b03030";
        c.statusGray       = "#6272a4";

        c.badgeTotpBg      = "#282a36";
        c.badgeTotpBorder  = "#bd93f9";
        c.badgeTotpText    = "#f8f8f2";

        c.fontFamily         = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif";
        c.fontSize           = "12px";
        c.terminalFontFamily = "Monospace";
        c.terminalFontSize   = 11;
        c.borderRadius       = "4px";
        c.iconTheme          = "auto";
        c.iconColor          = "#f8f8f2";
        c.iconColorMuted     = "#6272a4";
        c.iconColorAccent    = "#bd93f9";

        c.terminalBgColor    = "#282a36";
        c.terminalFgColor    = "#f8f8f2";
        c.terminalCursorColor = "#bd93f9";
        c.terminalSelectionBg = "#44475a80";

        c.ansiBlack          = "#21222c";
        c.ansiRed            = "#ff5555";
        c.ansiGreen          = "#50fa7b";
        c.ansiYellow         = "#f1fa8c";
        c.ansiBlue           = "#bd93f9";
        c.ansiMagenta        = "#ff79c6";
        c.ansiCyan           = "#8be9fd";
        c.ansiWhite          = "#f8f8f2";
        c.ansiBrightBlack    = "#6272a4";
        c.ansiBrightRed      = "#ff6e6e";
        c.ansiBrightGreen    = "#69ff94";
        c.ansiBrightYellow   = "#ffffa5";
        c.ansiBrightBlue     = "#d6acff";
        c.ansiBrightMagenta  = "#ff92df";
        c.ansiBrightCyan     = "#a4ffff";
        c.ansiBrightWhite    = "#ffffff";
        return c;
    }
    return c;
}

bool Theme::applyPreset(ThemePreset preset) {
    s_colors = getPresetColors(preset);
    return true;
}

bool Theme::applyPreset(const QString& presetName) {
    QString clean = presetName.trimmed().toLower();
    clean.remove(" ");
    clean.remove("-");
    clean.remove("_");
    if (clean.startsWith("arcdark")) {
        return applyPreset(ThemePreset::ArcDark);
    } else if (clean.startsWith("arclight")) {
        return applyPreset(ThemePreset::ArcLight);
    } else if (clean.startsWith("norddark")) {
        return applyPreset(ThemePreset::NordDark);
    } else if (clean.startsWith("nordlight")) {
        return applyPreset(ThemePreset::NordLight);
    } else if (clean.startsWith("solarizeddark") || clean.startsWith("solarized")) {
        return applyPreset(ThemePreset::SolarizedDark);
    } else if (clean.startsWith("dracula")) {
        return applyPreset(ThemePreset::Dracula);
    } else if (clean.startsWith("nicetermdark") || clean.startsWith("dark") || clean.startsWith("default")) {
        return applyPreset(ThemePreset::NiceTermDark);
    }
    return false;
}

QStringList Theme::availablePresets() {
    return {"niceterm-dark", "arc-dark", "arc-light", "nord-dark", "nord-light", "solarized-dark", "dracula"};
}

ThemePreset Theme::presetFromString(const QString& name) {
    QString clean = name.trimmed().toLower();
    clean.remove(" ");
    clean.remove("-");
    clean.remove("_");
    if (clean.startsWith("arcdark")) return ThemePreset::ArcDark;
    if (clean.startsWith("arclight")) return ThemePreset::ArcLight;
    if (clean.startsWith("norddark")) return ThemePreset::NordDark;
    if (clean.startsWith("nordlight")) return ThemePreset::NordLight;
    if (clean.startsWith("solarizeddark") || clean.startsWith("solarized")) return ThemePreset::SolarizedDark;
    if (clean.startsWith("dracula")) return ThemePreset::Dracula;
    return ThemePreset::NiceTermDark;
}

QString Theme::presetToString(ThemePreset preset) {
    switch (preset) {
    case ThemePreset::ArcDark: return "arc-dark";
    case ThemePreset::ArcLight: return "arc-light";
    case ThemePreset::NordDark: return "nord-dark";
    case ThemePreset::NordLight: return "nord-light";
    case ThemePreset::SolarizedDark: return "solarized-dark";
    case ThemePreset::Dracula: return "dracula";
    case ThemePreset::NiceTermDark:
    default:
        return "niceterm-dark";
    }
}

void Theme::setFeels(const QString& fontFamily,
                     const QString& fontSize,
                     const QString& terminalFontFamily,
                     int terminalFontSize,
                     const QString& iconTheme,
                     const QString& borderRadius) {
    if (!fontFamily.isEmpty()) s_colors.fontFamily = fontFamily;
    if (!fontSize.isEmpty()) s_colors.fontSize = fontSize;
    if (!terminalFontFamily.isEmpty()) s_colors.terminalFontFamily = terminalFontFamily;
    if (terminalFontSize > 0) s_colors.terminalFontSize = terminalFontSize;
    if (!iconTheme.isEmpty()) s_colors.iconTheme = iconTheme;
    if (!borderRadius.isEmpty()) s_colors.borderRadius = borderRadius;
}

void Theme::setFontFamily(const QString& family) {
    if (!family.trimmed().isEmpty()) {
        s_colors.fontFamily = family.trimmed();
    }
}

void Theme::setFontSize(const QString& size) {
    if (!size.trimmed().isEmpty()) {
        s_colors.fontSize = size.trimmed();
    }
}

void Theme::setTerminalFont(const QString& family, int size) {
    if (!family.trimmed().isEmpty()) {
        s_colors.terminalFontFamily = family.trimmed();
    }
    if (size > 0) {
        s_colors.terminalFontSize = size;
    }
}

void Theme::setIconTheme(const QString& theme, const QString& baseColor) {
    if (!theme.trimmed().isEmpty()) {
        s_colors.iconTheme = theme.trimmed();
        QString clean = s_colors.iconTheme.toLower();
        if (clean == "light" || clean == "white" || clean == "bright") {
            s_colors.iconColor = "#eceff4";
        } else if (clean == "dark" || clean == "black") {
            s_colors.iconColor = "#2e3440";
        } else if (clean == "accent") {
            s_colors.iconColor = s_colors.accentBlue;
        }
    }
    if (!baseColor.trimmed().isEmpty()) {
        s_colors.iconColor = baseColor.trimmed();
    }
}

void Theme::setFontWeight(const QString& weight) {
    if (!weight.trimmed().isEmpty()) {
        s_colors.fontWeight = weight.trimmed();
    }
}

void Theme::setTerminalLineSpacing(double spacing) {
    if (spacing >= 0.5 && spacing <= 4.0) {
        s_colors.terminalLineSpacing = spacing;
    }
}

void Theme::setBorderRadius(const QString& radius) {
    if (!radius.trimmed().isEmpty()) {
        s_colors.borderRadius = radius.trimmed();
    }
}

QColor Theme::defaultIconColor() {
    QString it = s_colors.iconTheme.trimmed().toLower();
    if (it == "accent") {
        return defaultIconColorAccent();
    }
    // 1. Explicit iconColor configured in the theme takes precedence
    if (!s_colors.iconColor.isEmpty() && QColor::isValidColor(s_colors.iconColor)) {
        return QColor(s_colors.iconColor);
    }
    // 2. High-contrast adaptive fallback based on theme background lightness:
    return isDarkTheme() ? QColor("#d4d4d8") : QColor("#3b4252");
}

QColor Theme::defaultIconColorMuted() {
    if (!s_colors.iconColorMuted.isEmpty() && QColor::isValidColor(s_colors.iconColorMuted)) {
        return QColor(s_colors.iconColorMuted);
    }
    return isDarkTheme() ? QColor("#71717a") : QColor("#9aa2b1");
}

QColor Theme::defaultIconColorAccent() {
    if (!s_colors.iconColorAccent.isEmpty() && QColor::isValidColor(s_colors.iconColorAccent)) {
        return QColor(s_colors.iconColorAccent);
    }
    return QColor(s_colors.accentBlue);
}

QFont Theme::defaultTerminalFont() {
    QString fam = s_colors.terminalFontFamily.trimmed();
    if (fam.isEmpty()) {
        fam = "Monospace";
    }
    int sz = s_colors.terminalFontSize > 0 ? s_colors.terminalFontSize : 11;
    QFont f(fam, sz);
    f.setStyleHint(QFont::Monospace);
    QString tw = s_colors.terminalFontWeight.trimmed().toLower();
    if (tw == "bold" || tw == "700") {
        f.setWeight(QFont::Bold);
    } else {
        f.setWeight(QFont::Normal);
    }
    return f;
}

QString Theme::resolveGuiFontFamily(const QString& candidateList) {
    QString raw = candidateList.trimmed().isEmpty() ? s_colors.fontFamily.trimmed() : candidateList.trimmed();
    if (raw.isEmpty()) {
        return "SansSerif";
    }

    // If it's an explicit single font name (no commas and not a generic CSS keyword), return it directly
    if (!raw.contains(',') && raw != "-apple-system" && raw != "BlinkMacSystemFont" && raw != "sans-serif") {
        return raw;
    }

    // Parse comma-separated candidate list
    QStringList candidates;
    for (const QString& part : raw.split(',')) {
        QString clean = part.trimmed();
        clean.remove('\'');
        clean.remove('\"');
        if (!clean.isEmpty() && clean != "-apple-system" && clean != "BlinkMacSystemFont" && clean != "sans-serif") {
            candidates.append(clean);
        }
    }

    // High quality sans-serif font fallbacks across Linux, Windows, macOS
    candidates << "Segoe UI" << "Inter" << "Roboto" << "Ubuntu" << "Cantarell"
               << "Noto Sans" << "Liberation Sans" << "DejaVu Sans" << "Arial" << "Helvetica Neue";

    QFontDatabase db;
    const QStringList installed = db.families();
    for (const QString& c : candidates) {
        if (installed.contains(c, Qt::CaseInsensitive)) {
            return c;
        }
    }

    QFont sysFont = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    if (!sysFont.family().isEmpty()) {
        return sysFont.family();
    }
    return "SansSerif";
}

QFont Theme::defaultGuiFont() {
    QString fam = resolveGuiFontFamily(s_colors.fontFamily);
    QFont f(fam);
    f.setStyleHint(QFont::SansSerif);

    QString szStr = s_colors.fontSize.trimmed().toLower();
    szStr.remove("px");
    szStr.remove("pt");
    bool ok = false;
    int parsed = szStr.toInt(&ok);
    int pt = (ok && parsed > 0) ? parsed : 10;
    f.setPointSize(pt);

    QString w = s_colors.fontWeight.trimmed().toLower();
    if (w == "bold" || w == "700") {
        f.setWeight(QFont::Bold);
    } else if (w == "medium" || w == "500" || w == "demibold" || w == "600") {
        f.setWeight(QFont::Medium);
    } else {
        f.setWeight(QFont::Normal);
    }
    return f;
}

bool Theme::isDarkTheme() {
    QColor bg(s_colors.bgBase);
    if (!bg.isValid()) {
        return true;
    }
    return bg.lightness() < 128;
}

bool Theme::loadTheme(const QString& filePath) {
    QString targetPath = filePath.trimmed();

    if (targetPath.isEmpty()) {
        if (AppConfig::isPortableMode()) {
            const QString portableDir = AppConfig::portableDirectory();
            const QString appDir = QCoreApplication::applicationDirPath();
            const QString portableCandidates[] = {
                defaultThemePath(),
                portableDir + "/themes/niceterm-dark.json",
                appDir + "/theme.json",
                appDir + "/themes/niceterm-dark.json"
            };
            for (const auto& path : portableCandidates) {
                if (QFileInfo::exists(path)) {
                    targetPath = path;
                    break;
                }
            }
        } else {
            // Search default locations in priority order
            const QString candidates[] = {
                defaultThemePath(),
                QDir::homePath() + "/.config/NiceTerm/NiceTerm/theme.json",
                QDir::homePath() + "/.config/NiceTerm/theme.json",
                QDir::homePath() + "/.config/niceterm/theme.json",
                QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/theme.json",
                QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/niceterm/theme.json",
                QCoreApplication::applicationDirPath() + "/theme.json",
                QDir::currentPath() + "/theme.json",
                QCoreApplication::applicationDirPath() + "/themes/niceterm-dark.json",
                QDir::currentPath() + "/themes/niceterm-dark.json",
                QCoreApplication::applicationDirPath() + "/../share/niceterm/themes/niceterm-dark.json",
                QDir::homePath() + "/.local/share/niceterm/themes/niceterm-dark.json",
                "/usr/local/share/niceterm/themes/niceterm-dark.json",
                "/usr/share/niceterm/themes/niceterm-dark.json"
            };
            for (const auto& path : candidates) {
                if (QFileInfo::exists(path)) {
                    targetPath = path;
                    break;
                }
            }
        }
    } else if (!QFileInfo::exists(targetPath)) {
        // Check if name matches a preset name or file in themes/
        if (applyPreset(targetPath)) {
            return true;
        }
        const QString themedCandidates[] = {
            QDir::currentPath() + "/themes/" + targetPath + ".json",
            QDir::currentPath() + "/themes/" + targetPath,
            QCoreApplication::applicationDirPath() + "/themes/" + targetPath + ".json",
            QCoreApplication::applicationDirPath() + "/themes/" + targetPath,
            QCoreApplication::applicationDirPath() + "/../share/niceterm/themes/" + targetPath + ".json",
            QCoreApplication::applicationDirPath() + "/../share/niceterm/themes/" + targetPath,
            QDir::homePath() + "/.local/share/niceterm/themes/" + targetPath + ".json",
            QDir::homePath() + "/.local/share/niceterm/themes/" + targetPath,
            "/usr/local/share/niceterm/themes/" + targetPath + ".json",
            "/usr/share/niceterm/themes/" + targetPath + ".json"
        };
        for (const auto& path : themedCandidates) {
            if (QFileInfo::exists(path)) {
                targetPath = path;
                break;
            }
        }
    }

    // If still not found, return false (retain current palette)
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

    bool ok = loadFromJson(doc.object());
    if (ok && targetPath != defaultThemePath() && !QFileInfo::exists(defaultThemePath())) {
        saveTheme(defaultThemePath());
    }
    return ok;
}

bool Theme::loadFromJson(const QJsonObject& json) {
    auto readString = [&json](const QString& key, QString& target) {
        if (json.contains(key) && json[key].isString()) {
            QString val = json[key].toString().trimmed();
            if (!val.isEmpty()) {
                target = val;
            }
        }
    };

    // Surfaces & Backgrounds
    readString("bgBase", s_colors.bgBase);
    readString("bgSurface", s_colors.bgSurface);
    readString("bgElevated", s_colors.bgElevated);
    readString("bgActive", s_colors.bgActive);
    readString("bgHeaderActive", s_colors.bgHeaderActive);
    readString("bgHeaderInactive", s_colors.bgHeaderInactive);

    // Typography
    readString("textPrimary", s_colors.textPrimary);
    readString("textSecondary", s_colors.textSecondary);
    readString("textMuted", s_colors.textMuted);
    readString("textDim", s_colors.textDim);

    // Borders
    readString("borderDefault", s_colors.borderDefault);
    readString("borderHeader", s_colors.borderHeader);
    readString("borderActive", s_colors.borderActive);
    readString("borderFocus", s_colors.borderFocus);
    readString("borderSubtle", s_colors.borderSubtle);

    // Accents & Buttons
    readString("accentBlue", s_colors.accentBlue);
    readString("accentBlueDark", s_colors.accentBlueDark);
    readString("accentBlueHover", s_colors.accentBlueHover);
    readString("accentBlueLight", s_colors.accentBlueLight);

    // Status
    readString("statusGreen", s_colors.statusGreen);
    readString("statusYellow", s_colors.statusYellow);
    readString("statusRed", s_colors.statusRed);
    readString("statusRedHover", s_colors.statusRedHover);
    readString("statusRedPressed", s_colors.statusRedPressed);
    readString("statusGray", s_colors.statusGray);

    // Badges
    readString("badgeTotpBg", s_colors.badgeTotpBg);
    readString("badgeTotpBorder", s_colors.badgeTotpBorder);
    readString("badgeTotpText", s_colors.badgeTotpText);

    // Feels (Typography, Geometry & Icon Styling)
    readString("fontFamily", s_colors.fontFamily);
    readString("fontSize", s_colors.fontSize);
    readString("fontWeight", s_colors.fontWeight);
    readString("terminalFontFamily", s_colors.terminalFontFamily);
    if (json.contains("terminalFontSize") && json["terminalFontSize"].isDouble()) {
        s_colors.terminalFontSize = json["terminalFontSize"].toInt();
    }
    readString("terminalFontWeight", s_colors.terminalFontWeight);
    if (json.contains("terminalLineSpacing") && json["terminalLineSpacing"].isDouble()) {
        s_colors.terminalLineSpacing = json["terminalLineSpacing"].toDouble();
    }
    readString("borderRadius", s_colors.borderRadius);
    readString("iconTheme", s_colors.iconTheme);
    readString("iconColor", s_colors.iconColor);
    readString("iconColorMuted", s_colors.iconColorMuted);
    readString("iconColorAccent", s_colors.iconColorAccent);

    // Terminal Viewport, Cursor & Selection
    readString("terminalBgColor", s_colors.terminalBgColor);
    readString("terminalFgColor", s_colors.terminalFgColor);
    readString("terminalCursorColor", s_colors.terminalCursorColor);
    readString("terminalCursorShape", s_colors.terminalCursorShape);
    if (json.contains("terminalCursorBlink") && json["terminalCursorBlink"].isBool()) {
        s_colors.terminalCursorBlink = json["terminalCursorBlink"].toBool();
    }
    readString("terminalSelectionBg", s_colors.terminalSelectionBg);
    readString("terminalSelectionFg", s_colors.terminalSelectionFg);

    // 16 ANSI Palette Colors
    readString("ansiBlack", s_colors.ansiBlack);
    readString("ansiRed", s_colors.ansiRed);
    readString("ansiGreen", s_colors.ansiGreen);
    readString("ansiYellow", s_colors.ansiYellow);
    readString("ansiBlue", s_colors.ansiBlue);
    readString("ansiMagenta", s_colors.ansiMagenta);
    readString("ansiCyan", s_colors.ansiCyan);
    readString("ansiWhite", s_colors.ansiWhite);
    readString("ansiBrightBlack", s_colors.ansiBrightBlack);
    readString("ansiBrightRed", s_colors.ansiBrightRed);
    readString("ansiBrightGreen", s_colors.ansiBrightGreen);
    readString("ansiBrightYellow", s_colors.ansiBrightYellow);
    readString("ansiBrightBlue", s_colors.ansiBrightBlue);
    readString("ansiBrightMagenta", s_colors.ansiBrightMagenta);
    readString("ansiBrightCyan", s_colors.ansiBrightCyan);
    readString("ansiBrightWhite", s_colors.ansiBrightWhite);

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

    json["fontFamily"] = s_colors.fontFamily;
    json["fontSize"] = s_colors.fontSize;
    json["fontWeight"] = s_colors.fontWeight;
    json["terminalFontFamily"] = s_colors.terminalFontFamily;
    json["terminalFontSize"] = s_colors.terminalFontSize;
    json["terminalFontWeight"] = s_colors.terminalFontWeight;
    json["terminalLineSpacing"] = s_colors.terminalLineSpacing;
    json["borderRadius"] = s_colors.borderRadius;
    json["iconTheme"] = s_colors.iconTheme;
    json["iconColor"] = s_colors.iconColor;
    json["iconColorMuted"] = s_colors.iconColorMuted;
    json["iconColorAccent"] = s_colors.iconColorAccent;

    // Terminal Viewport, Cursor & Selection
    json["terminalBgColor"] = s_colors.terminalBgColor;
    json["terminalFgColor"] = s_colors.terminalFgColor;
    json["terminalCursorColor"] = s_colors.terminalCursorColor;
    json["terminalCursorShape"] = s_colors.terminalCursorShape;
    json["terminalCursorBlink"] = s_colors.terminalCursorBlink;
    json["terminalSelectionBg"] = s_colors.terminalSelectionBg;
    json["terminalSelectionFg"] = s_colors.terminalSelectionFg;

    // 16 ANSI Palette Colors
    json["ansiBlack"] = s_colors.ansiBlack;
    json["ansiRed"] = s_colors.ansiRed;
    json["ansiGreen"] = s_colors.ansiGreen;
    json["ansiYellow"] = s_colors.ansiYellow;
    json["ansiBlue"] = s_colors.ansiBlue;
    json["ansiMagenta"] = s_colors.ansiMagenta;
    json["ansiCyan"] = s_colors.ansiCyan;
    json["ansiWhite"] = s_colors.ansiWhite;
    json["ansiBrightBlack"] = s_colors.ansiBrightBlack;
    json["ansiBrightRed"] = s_colors.ansiBrightRed;
    json["ansiBrightGreen"] = s_colors.ansiBrightGreen;
    json["ansiBrightYellow"] = s_colors.ansiBrightYellow;
    json["ansiBrightBlue"] = s_colors.ansiBrightBlue;
    json["ansiBrightMagenta"] = s_colors.ansiBrightMagenta;
    json["ansiBrightCyan"] = s_colors.ansiBrightCyan;
    json["ansiBrightWhite"] = s_colors.ansiBrightWhite;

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

QString Theme::getStyleSheet() {
    return getDarkStyleSheet();
}

QPalette Theme::buildPalette() {
    QPalette pal;
    QColor bgBase(s_colors.bgBase);
    QColor bgSurface(s_colors.bgSurface);
    QColor bgElevated(s_colors.bgElevated);
    QColor textPrimary(s_colors.textPrimary);
    QColor textMuted(s_colors.textMuted);
    QColor textBright(Qt::white);
    QColor accent(s_colors.accentBlue);

    pal.setColor(QPalette::Window, bgBase);
    pal.setColor(QPalette::WindowText, textPrimary);
    pal.setColor(QPalette::Base, bgSurface);
    pal.setColor(QPalette::AlternateBase, bgElevated);
    pal.setColor(QPalette::ToolTipBase, bgElevated);
    pal.setColor(QPalette::ToolTipText, textPrimary);
    pal.setColor(QPalette::Text, textPrimary);
    pal.setColor(QPalette::Button, bgElevated);
    pal.setColor(QPalette::ButtonText, textPrimary);
    pal.setColor(QPalette::BrightText, textBright);
    pal.setColor(QPalette::Highlight, accent);
    pal.setColor(QPalette::HighlightedText, textBright);
    pal.setColor(QPalette::PlaceholderText, textMuted);
    pal.setColor(QPalette::Disabled, QPalette::Text, textMuted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, textMuted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, textMuted);
    return pal;
}

QString Theme::getDarkStyleSheet() {
    const auto& c = s_colors;
    QString qss = QString::fromUtf8(R"(
        QMainWindow, QDialog {
            background-color: %bgBase%;
            color: %textSecondary%;
        }
        QWidget {
            color: %textSecondary%;
            font-family: %fontFamily%;
            font-size: %fontSize%;
            font-weight: %fontWeight%;
        }
        QLabel {
            background: transparent;
            background-color: transparent;
            color: %textSecondary%;
        }
        QToolTip {
            background-color: %bgElevated%;
            color: %textPrimary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 3px 6px;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: normal;
        }

        /* PushButtons & Dialog Buttons */
        QPushButton {
            background-color: %bgElevated%;
            color: %textSecondary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 5px 14px;
            font-size: 11px;
            font-weight: 500;
            min-height: 18px;
            qproperty-iconSize: 14px 14px;
        }
        QPushButton:hover {
            background-color: %borderSubtle%;
            color: %textPrimary%;
            border-color: %borderActive%;
        }
        QPushButton:pressed {
            background-color: %bgBase%;
        }
        QPushButton:disabled {
            background-color: %bgElevated%;
            color: %textDim%;
            border-color: %borderDefault%;
        }
        QPushButton:default, QPushButton#primaryButton {
            background-color: %accentBlueDark%;
            color: #ffffff;
            border: 1px solid %accentBlue%;
            font-weight: 600;
        }
        QPushButton:default:hover, QPushButton#primaryButton:hover {
            background-color: %accentBlueHover%;
            border-color: %accentBlue%;
        }
        QPushButton:default:pressed, QPushButton#primaryButton:pressed {
            background-color: %accentBlueDark%;
        }

        /* ComboBox Dropdowns */
        QComboBox {
            background-color: %bgSurface%;
            color: %textSecondary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 4px 8px;
            font-size: 11px;
            min-height: 18px;
        }
        QComboBox:hover {
            border-color: %borderActive%;
        }
        QComboBox:focus {
            border-color: %borderFocus%;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 20px;
            border-left: 1px solid %borderDefault%;
            border-top-right-radius: %borderRadius%;
            border-bottom-right-radius: %borderRadius%;
        }
        QComboBox QAbstractItemView {
            background-color: %bgSurface%;
            color: %textSecondary%;
            border: 1px solid %borderSubtle%;
            selection-background-color: %accentBlue%;
            selection-color: #ffffff;
            outline: none;
            padding: 2px;
        }

        /* SpinBoxes */
        QSpinBox, QDoubleSpinBox {
            background-color: %bgSurface%;
            color: %textSecondary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 4px 8px;
            font-size: 11px;
            min-height: 18px;
        }
        QSpinBox:hover, QDoubleSpinBox:hover {
            border-color: %borderActive%;
        }
        QSpinBox:focus, QDoubleSpinBox:focus {
            border-color: %borderFocus%;
        }
        QSpinBox::up-button, QSpinBox::down-button,
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
            background-color: %bgElevated%;
            border: none;
            width: 16px;
        }
        QSpinBox::up-button:hover, QSpinBox::down-button:hover,
        QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover {
            background-color: %borderSubtle%;
        }

        /* Group Boxes */
        QGroupBox {
            background-color: transparent;
            border: 1px solid %borderDefault%;
            border-radius: %borderRadius%;
            margin-top: 14px;
            padding: 14px 10px 10px 10px;
            font-size: 11px;
            font-weight: 600;
            color: %textPrimary%;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            left: 10px;
            padding: 0 4px;
            color: %textMuted%;
            font-size: 11px;
            font-weight: bold;
        }

        /* CheckBoxes */
        QCheckBox {
            color: %textSecondary%;
            spacing: 6px;
            font-size: 11px;
        }
        QCheckBox::indicator {
            width: 14px;
            height: 14px;
            border: 1px solid %borderSubtle%;
            border-radius: 3px;
            background-color: %bgSurface%;
        }
        QCheckBox::indicator:hover {
            border-color: %borderActive%;
        }
        QCheckBox::indicator:checked {
            background-color: %accentBlueDark%;
            border-color: %accentBlue%;
        }

        /* Menu Bar & Menus */
        QMenuBar {
            background-color: %bgBase%;
            color: %textMuted%;
            border-bottom: 1px solid %borderDefault%;
            padding: 2px 6px;
            font-size: 12px;
        }
        QMenuBar::item {
            padding: 4px 8px;
            border-radius: %borderRadius%;
            background: transparent;
        }
        QMenuBar::item:selected {
            background-color: %bgElevated%;
            color: %textPrimary%;
        }
        QMenu {
            background-color: %bgSurface%;
            color: %textSecondary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 24px 6px 12px;
            border-radius: %borderRadius%;
        }
        QMenu::item:selected {
            background-color: %accentBlue%;
            color: #ffffff;
        }
        QMenu::separator {
            height: 1px;
            background-color: %borderDefault%;
            margin: 4px 0;
        }

        /* ToolBar & ToolButtons */
        QToolBar {
            background-color: %bgBase%;
            border-bottom: 1px solid %borderDefault%;
            spacing: 4px;
            padding: 2px 6px;
        }
        QToolBar::separator {
            width: 1px;
            background-color: %borderDefault%;
            margin: 4px 6px;
        }
        QToolButton {
            background-color: transparent;
            color: %textSecondary%;
            border: none;
            border-radius: %borderRadius%;
            padding: 4px;
        }
        QToolButton:hover {
            background-color: %bgElevated%;
        }
        QToolButton:pressed {
            background-color: %borderSubtle%;
        }
        QToolButton::menu-indicator {
            image: none;
        }

        /* Scroll Areas */
        QScrollArea {
            background-color: transparent;
            border: none;
        }
        QScrollArea > QWidget, QScrollArea > QWidget > QWidget {
            background-color: transparent;
        }

        /* QTabWidget & QTabBar Styling */
        QTabWidget {
            background-color: %bgBase%;
        }
        QTabWidget::pane {
            border: 1px solid %borderDefault%;
            background-color: %bgActive%;
            top: -1px;
        }
        QTabWidget::tab-bar {
            left: 0px;
        }
        QTabBar {
            background-color: %bgBase%;
            qproperty-drawBase: 0;
            border: none;
            font-family: %fontFamily%;
        }
        QTabBar::tab {
            background-color: %bgSurface%;
            color: %textMuted%;
            border: 1px solid %borderDefault%;
            border-bottom: 1px solid %borderDefault%;
            padding: 6px 14px 6px 12px;
            border-top-left-radius: %borderRadius%;
            border-top-right-radius: %borderRadius%;
            margin-right: 2px;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: 500;
        }
        QTabBar::tab:selected {
            background-color: %bgActive%;
            color: %textPrimary%;
            border: 1px solid %borderDefault%;
            border-top: 2px solid %accentBlue%;
            border-bottom: 1px solid %bgActive%;
            font-family: %fontFamily%;
            font-weight: 600;
        }
        QTabBar::tab:hover:!selected {
            background-color: %bgElevated%;
            color: %textSecondary%;
        }
        QTabBar::close-button {
            subcontrol-position: right;
            margin: 2px;
            padding: 1px;
            border-radius: 3px;
        }
        QTabBar::close-button:hover {
            background-color: %statusRedHover%;
        }
        QTabBar::close-button:pressed {
            background-color: %statusRedPressed%;
        }

        /* TabBar action and close buttons */
        QToolButton#tabCloseButton {
            border: none;
            background: transparent;
            border-radius: %borderRadius%;
            padding: 2px;
            margin-left: 4px;
        }
        QToolButton#tabCloseButton:hover {
            background-color: %statusRedHover%;
            color: #ffffff;
        }
        QToolButton#tabCloseButton:pressed {
            background-color: %statusRedPressed%;
        }
        QToolButton#newTabButton {
            border: none;
            background: transparent;
            border-radius: %borderRadius%;
            margin: 2px;
        }
        QToolButton#newTabButton:hover {
            background-color: %bgElevated%;
        }

        /* File Dialogs */
        QFileDialog QAbstractItemView, QFileDialog QTreeView, QFileDialog QListView, QFileDialog QTableView {
            background-color: %bgSurface%;
            alternate-background-color: %bgElevated%;
            color: %textPrimary%;
            border: 1px solid %borderDefault%;
            selection-background-color: %accentBlue%;
            selection-color: #ffffff;
            outline: none;
        }
        QFileDialog QAbstractItemView::item:hover, QFileDialog QTreeView::item:hover, QFileDialog QListView::item:hover {
            background-color: %bgActive%;
        }
        QFileDialog QAbstractItemView::item:selected, QFileDialog QTreeView::item:selected, QFileDialog QListView::item:selected {
            background-color: %accentBlue%;
            color: #ffffff;
        }
        QFileDialog QHeaderView::section {
            background-color: %bgElevated%;
            color: %textSecondary%;
            border: none;
            border-right: 1px solid %borderDefault%;
            border-bottom: 1px solid %borderDefault%;
            padding: 4px 8px;
            font-size: 11px;
        }
        QFileDialog QToolButton {
            background-color: %bgElevated%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 3px;
        }
        QFileDialog QToolButton:hover {
            background-color: %bgActive%;
            border-color: %borderActive%;
        }

        /* Splitters & Docks */
        QSplitter::handle {
            background-color: %borderDefault%;
        }
        QSplitter::handle:hover {
            background-color: %accentBlue%;
        }
        QDockWidget {
            background-color: %bgBase%;
            titlebar-close-icon: none;
            titlebar-normal-icon: none;
            color: %textMuted%;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: bold;
        }
        QDockWidget::title {
            background-color: %bgBase%;
            color: %textMuted%;
            border-bottom: 1px solid %borderDefault%;
            padding: 6px 8px;
            letter-spacing: 0.5px;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: bold;
        }

        /* SessionNavigator */
        QWidget#sessionNavigator {
            background-color: %bgBase%;
            color: %textSecondary%;
            font-family: %fontFamily%;
        }
        QLabel#navigatorTitle {
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: bold;
            color: %textMuted%;
            letter-spacing: 0.5px;
            background: transparent;
            background-color: transparent;
        }

        /* Terminal Pane Header & Title */
        QWidget#paneHeader, QWidget#terminalHeader {
            background-color: %bgHeaderInactive%;
            border-bottom: 1px solid %borderHeader%;
        }
        QWidget#paneHeader[active="true"], QWidget#terminalHeader[active="true"] {
            background-color: %bgHeaderActive%;
            border-bottom: 1px solid %borderHeader%;
        }
        QLabel#paneTitle {
            background: transparent;
            background-color: transparent;
            color: %textMuted%;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: 600;
        }
        QLabel#paneTitle[active="true"] {
            color: %textPrimary%;
        }
        QToolButton#paneReconnectButton {
            border: none;
            background: transparent;
            border-radius: %borderRadius%;
            padding: 2px;
        }
        QToolButton#paneReconnectButton:hover {
            background-color: %bgElevated%;
        }
        QToolButton#paneReconnectButton:pressed {
            background-color: %borderSubtle%;
        }
        QToolButton#paneCloseButton {
            border: none;
            background: transparent;
            border-radius: %borderRadius%;
            padding: 2px;
        }
        QToolButton#paneCloseButton:hover {
            background-color: %statusRedHover%;
            color: #ffffff;
        }
        QToolButton#paneCloseButton:pressed {
            background-color: %statusRedPressed%;
        }

        /* Trees & Lists */
        QTreeWidget, QListWidget {
            background-color: %bgBase%;
            color: %textSecondary%;
            border: 1px solid %borderDefault%;
            border-radius: %borderRadius%;
            outline: none;
            font-family: %fontFamily%;
            font-size: 11px;
            selection-background-color: transparent;
        }
        QTreeWidget::branch {
            background-color: transparent;
        }
        QTreeWidget::branch:selected {
            background-color: transparent;
        }
        QTreeWidget::branch:hover {
            background-color: transparent;
        }
        QTreeWidget::item, QListWidget::item {
            padding: 4px 6px;
            border-radius: %borderRadius%;
            font-family: %fontFamily%;
        }
        QTreeWidget::item:hover, QListWidget::item:hover {
            background-color: %bgElevated%;
        }
        QTreeWidget::item:selected, QListWidget::item:selected {
            background-color: %accentBlue%;
            color: #ffffff;
        }

        /* Tables & TableHeaders */
        QTableWidget, QTableView {
            background-color: %bgBase%;
            alternate-background-color: %bgSurface%;
            color: %textSecondary%;
            gridline-color: %borderDefault%;
            border: 1px solid %borderDefault%;
            border-radius: %borderRadius%;
            outline: none;
            font-family: %fontFamily%;
            font-size: 11px;
            selection-background-color: %accentBlue%;
            selection-color: #ffffff;
        }
        QTableWidget::item, QTableView::item {
            padding: 4px 6px;
            border: none;
        }
        QTableWidget::item:hover, QTableView::item:hover {
            background-color: %bgElevated%;
        }
        QTableWidget::item:selected, QTableView::item:selected {
            background-color: %accentBlue%;
            color: #ffffff;
        }
        QHeaderView {
            background-color: %bgSurface%;
            border: none;
        }
        QHeaderView::section {
            background-color: %bgSurface%;
            color: %textMuted%;
            border: none;
            border-right: 1px solid %borderDefault%;
            border-bottom: 1px solid %borderDefault%;
            padding: 5px 8px;
            font-family: %fontFamily%;
            font-size: 11px;
            font-weight: 600;
        }
        QHeaderView::section:hover {
            background-color: %bgElevated%;
            color: %textPrimary%;
        }

        /* Progress Bars */
        QProgressBar {
            background-color: %bgElevated%;
            color: %textPrimary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            text-align: center;
            font-family: %fontFamily%;
            font-size: 10px;
            font-weight: 500;
        }
        QProgressBar::chunk {
            background-color: %accentBlue%;
            border-radius: %borderRadius%;
        }

        /* LineEdit, TextEdit */
        QLineEdit, QTextEdit, QPlainTextEdit {
            background-color: %bgSurface%;
            color: %textPrimary%;
            border: 1px solid %borderSubtle%;
            border-radius: %borderRadius%;
            padding: 4px 8px;
            font-size: 11px;
        }
        QLineEdit:focus, QTextEdit:focus, QPlainTextEdit:focus {
            border-color: %borderFocus%;
        }

        /* Dialog Button Box */
        QDialogButtonBox {
            border-top: 1px solid %borderDefault%;
            padding-top: 10px;
        }

        /* Status Bar */
        QStatusBar {
            background-color: %bgBase%;
            color: %textMuted%;
            border-top: 1px solid %borderDefault%;
            font-size: 11px;
        }

        /* Scrollbars */
        QScrollBar:vertical {
            background: %bgBase%;
            width: 8px;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: %borderSubtle%;
            min-height: 20px;
            border-radius: %borderRadius%;
        }
        QScrollBar::handle:vertical:hover {
            background: %borderActive%;
        }
        QScrollBar:horizontal {
            background: %bgBase%;
            height: 8px;
            margin: 0;
        }
        QScrollBar::handle:horizontal {
            background: %borderSubtle%;
            min-width: 20px;
            border-radius: %borderRadius%;
        }
        QScrollBar::handle:horizontal:hover {
            background: %borderActive%;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            height: 0px;
            width: 0px;
        }
    )");

    qss.replace("%bgBase%", c.bgBase);
    qss.replace("%bgSurface%", c.bgSurface);
    qss.replace("%bgElevated%", c.bgElevated);
    qss.replace("%bgActive%", c.bgActive);
    qss.replace("%bgHeaderActive%", c.bgHeaderActive);
    qss.replace("%bgHeaderInactive%", c.bgHeaderInactive);

    qss.replace("%textPrimary%", c.textPrimary);
    qss.replace("%textSecondary%", c.textSecondary);
    qss.replace("%textMuted%", c.textMuted);
    qss.replace("%textDim%", c.textDim);

    qss.replace("%borderDefault%", c.borderDefault);
    qss.replace("%borderHeader%", c.borderHeader);
    qss.replace("%borderActive%", c.borderActive);
    qss.replace("%borderFocus%", c.borderFocus);
    qss.replace("%borderSubtle%", c.borderSubtle);

    qss.replace("%accentBlue%", c.accentBlue);
    qss.replace("%accentBlueDark%", c.accentBlueDark);
    qss.replace("%accentBlueHover%", c.accentBlueHover);
    qss.replace("%accentBlueLight%", c.accentBlueLight);

    qss.replace("%statusGreen%", c.statusGreen);
    qss.replace("%statusYellow%", c.statusYellow);
    qss.replace("%statusRed%", c.statusRed);
    qss.replace("%statusRedHover%", c.statusRedHover);
    qss.replace("%statusRedPressed%", c.statusRedPressed);
    qss.replace("%statusGray%", c.statusGray);

    qss.replace("%fontFamily%", c.fontFamily);
    qss.replace("%fontSize%", c.fontSize);
    qss.replace("%fontWeight%", c.fontWeight.isEmpty() ? "normal" : c.fontWeight);
    qss.replace("%borderRadius%", c.borderRadius);

    return qss;
}

QString Theme::statusDotStyle(StatusState state) {
    const auto& c = s_colors;
    QString color = c.statusGray;
    switch (state) {
        case StatusState::Connected:
            color = c.statusGreen;
            break;
        case StatusState::Connecting:
            color = c.statusYellow;
            break;
        case StatusState::Disconnected:
            color = c.statusRed;
            break;
        case StatusState::Idle:
        default:
            color = c.statusGray;
            break;
    }
    return QString("border-radius: 4px; background-color: %1; min-width: 8px; max-width: 8px; min-height: 8px; max-height: 8px;").arg(color);
}

QString Theme::paneHeaderStyle(bool active) {
    const auto& c = s_colors;
    QString bg = active ? c.bgHeaderActive : c.bgHeaderInactive;
    QString border = c.borderHeader;
    return QString(
        "QWidget#paneHeader, QWidget#terminalHeader {"
        "  background-color: %1;"
        "  border-bottom: 1px solid %2;"
        "}"
    ).arg(bg, border);
}

QString Theme::paneBorderStyle(bool active) {
    const auto& c = s_colors;
    QString borderCol = active ? c.borderActive : c.borderDefault;
    return QString(
        "NiceTerm--TerminalPane {"
        "  border: 1px solid %1;"
        "}"
    ).arg(borderCol);
}

QString Theme::paneTitleStyle(bool active) {
    QString col = active ? s_colors.textPrimary : s_colors.textMuted;
    return QString("background: transparent; background-color: transparent; font-family: %1; font-size: 11px; font-weight: 600; color: %2;")
        .arg(s_colors.fontFamily, col);
}

QString Theme::paneLogBadgeStyle() {
    return QString("background-color: %1; color: white; border-radius: %2; padding: 1px 4px; font-size: 9px; font-weight: bold;")
        .arg(s_colors.statusRedHover, s_colors.borderRadius);
}

QString Theme::headerIconButtonStyle() {
    return QString(
        "QToolButton { border: none; background: transparent; border-radius: %1; padding: 2px; }"
        "QToolButton:hover { background-color: %2; }"
        "QToolButton:pressed { background-color: %3; }"
    ).arg(s_colors.borderRadius, s_colors.bgElevated, s_colors.borderSubtle);
}

QString Theme::paneReconnectButtonStyle() {
    return QString(
        "QToolButton#paneReconnectButton { border: none; background: transparent; border-radius: %1; padding: 2px; }"
        "QToolButton#paneReconnectButton:hover { background-color: %2; }"
        "QToolButton#paneReconnectButton:pressed { background-color: %3; }"
    ).arg(s_colors.borderRadius, s_colors.bgElevated, s_colors.borderSubtle);
}

QString Theme::paneCloseButtonStyle() {
    return QString(
        "QToolButton#paneCloseButton { border: none; background: transparent; border-radius: %1; padding: 2px; }"
        "QToolButton#paneCloseButton:hover { background-color: %2; color: #ffffff; }"
        "QToolButton#paneCloseButton:pressed { background-color: %3; }"
    ).arg(s_colors.borderRadius, s_colors.statusRedHover, s_colors.statusRedPressed);
}

QString Theme::tabCloseButtonStyle() {
    return QString(
        "QToolButton#tabCloseButton { border: none; background: transparent; border-radius: %1; padding: 2px; margin-left: 4px; }"
        "QToolButton#tabCloseButton:hover { background-color: %2; color: #ffffff; }"
        "QToolButton#tabCloseButton:pressed { background-color: %3; }"
    ).arg(s_colors.borderRadius, s_colors.statusRedHover, s_colors.statusRedPressed);
}

QString Theme::newTabButtonStyle() {
    return QString(
        "QToolButton { border: none; background: transparent; border-radius: %1; margin: 2px; }"
        "QToolButton:hover { background-color: %2; }"
    ).arg(s_colors.borderRadius, s_colors.bgElevated);
}

QString Theme::navigatorTitleStyle() {
    return QString("font-family: %1; font-size: 11px; font-weight: bold; color: %2; letter-spacing: 0.5px;")
        .arg(s_colors.fontFamily, s_colors.textMuted);
}

QString Theme::statusBarLabelStyle() {
    return QString("color: %1; font-family: %2; font-size: 11px;").arg(s_colors.textSecondary, s_colors.fontFamily);
}

QString Theme::statusBarMutedStyle() {
    return QString("color: %1; font-family: %2; font-size: 11px; padding: 0 8px;").arg(s_colors.textMuted, s_colors.fontFamily);
}

QString Theme::statusBarRecordingStyle(bool isRecording) {
    if (isRecording) {
        return QString("color: %1; font-family: %2; font-weight: bold; font-size: 11px; padding: 0 8px;").arg(s_colors.statusRed, s_colors.fontFamily);
    } else {
        return QString("color: %1; font-family: %2; font-size: 11px; padding: 0 8px;").arg(s_colors.textMuted, s_colors.fontFamily);
    }
}

QString Theme::authDialogTitleStyle() {
    return QString("font-family: %1; font-size: 14px; font-weight: bold; color: %2;").arg(s_colors.fontFamily, s_colors.textPrimary);
}

QString Theme::authDialogHostStyle() {
    return QString("font-family: %1; font-size: 11px; color: %2;").arg(s_colors.fontFamily, s_colors.textMuted);
}

QString Theme::authDialogPromptStyle() {
    return QString("font-family: %1; font-size: 12px; color: %2;").arg(s_colors.fontFamily, s_colors.textSecondary);
}

QString Theme::authDialogCodeEditStyle() {
    return QString("font-family: %1; font-size: 15px; font-weight: bold; padding: 8px 12px; letter-spacing: 2px; border: 1px solid %2; border-radius: %3; background: %4; color: %5;")
        .arg(s_colors.fontFamily, s_colors.borderFocus, s_colors.borderRadius, s_colors.bgSurface, s_colors.textPrimary);
}

QString Theme::authDialogTotpButtonStyle() {
    return QString("background-color: %1; color: white; padding: 6px 12px; font-weight: bold; border-radius: %2;").arg(s_colors.accentBlueDark, s_colors.borderRadius);
}

QString Theme::authDialogOkButtonStyle() {
    return QString("background-color: %1; color: white; font-weight: bold; padding: 6px 16px; border-radius: %2;").arg(s_colors.statusGreen, s_colors.borderRadius);
}

QString Theme::sessionDialogTotpPreviewStyle(bool isValid) {
    return isValid ? "font-weight: bold; color: #4ade80;" : QString("color: %1;").arg(s_colors.statusRed);
}

QRgb Theme::ansiColor(int index) {
    if (index < 0 || index >= 16) {
        return terminalFgColor().rgb();
    }
    QString hex = ansiColorHex(index);
    if (!hex.isEmpty() && QColor::isValidColor(hex)) {
        return QColor(hex).rgb();
    }
    return terminalFgColor().rgb();
}

QString Theme::ansiColorHex(int index) {
    switch (index) {
        case 0: return s_colors.ansiBlack;
        case 1: return s_colors.ansiRed;
        case 2: return s_colors.ansiGreen;
        case 3: return s_colors.ansiYellow;
        case 4: return s_colors.ansiBlue;
        case 5: return s_colors.ansiMagenta;
        case 6: return s_colors.ansiCyan;
        case 7: return s_colors.ansiWhite;
        case 8: return s_colors.ansiBrightBlack;
        case 9: return s_colors.ansiBrightRed;
        case 10: return s_colors.ansiBrightGreen;
        case 11: return s_colors.ansiBrightYellow;
        case 12: return s_colors.ansiBrightBlue;
        case 13: return s_colors.ansiBrightMagenta;
        case 14: return s_colors.ansiBrightCyan;
        case 15: return s_colors.ansiBrightWhite;
        default: return s_colors.terminalFgColor;
    }
}

QColor Theme::terminalBgColor() {
    if (!s_colors.terminalBgColor.isEmpty() && QColor::isValidColor(s_colors.terminalBgColor)) {
        return QColor(s_colors.terminalBgColor);
    }
    return isDarkTheme() ? QColor("#121214") : QColor("#ffffff");
}

QColor Theme::terminalFgColor() {
    if (!s_colors.terminalFgColor.isEmpty() && QColor::isValidColor(s_colors.terminalFgColor)) {
        return QColor(s_colors.terminalFgColor);
    }
    return isDarkTheme() ? QColor("#d4d4d8") : QColor("#2f343f");
}

QColor Theme::terminalCursorColor() {
    if (!s_colors.terminalCursorColor.isEmpty() && QColor::isValidColor(s_colors.terminalCursorColor)) {
        return QColor(s_colors.terminalCursorColor);
    }
    return defaultIconColorAccent();
}

QColor Theme::terminalSelectionColor() {
    if (!s_colors.terminalSelectionBg.isEmpty() && QColor::isValidColor(s_colors.terminalSelectionBg)) {
        return QColor(s_colors.terminalSelectionBg);
    }
    return QColor(59, 130, 246, 95);
}

QString Theme::terminalCursorShape() {
    QString shape = s_colors.terminalCursorShape.trimmed().toLower();
    if (shape == "bar" || shape == "ibeam" || shape == "beam") return "Bar";
    if (shape == "underline" || shape == "line") return "Underline";
    return "Block";
}

bool Theme::terminalCursorBlink() {
    return s_colors.terminalCursorBlink;
}

void Theme::setTerminalColors(const QString& bg, const QString& fg, const QString& cursor,
                              const QString& selection, const QString& shape, int blink) {
    if (!bg.trimmed().isEmpty()) s_colors.terminalBgColor = bg.trimmed();
    if (!fg.trimmed().isEmpty()) s_colors.terminalFgColor = fg.trimmed();
    if (!cursor.trimmed().isEmpty()) s_colors.terminalCursorColor = cursor.trimmed();
    if (!selection.trimmed().isEmpty()) s_colors.terminalSelectionBg = selection.trimmed();
    if (!shape.trimmed().isEmpty()) s_colors.terminalCursorShape = shape.trimmed();
    if (blink >= 0) s_colors.terminalCursorBlink = (blink != 0);
}

void Theme::setAnsiColor(int index, const QString& hexColor) {
    if (hexColor.trimmed().isEmpty() || !QColor::isValidColor(hexColor.trimmed())) return;
    QString clean = hexColor.trimmed();
    switch (index) {
        case 0: s_colors.ansiBlack = clean; break;
        case 1: s_colors.ansiRed = clean; break;
        case 2: s_colors.ansiGreen = clean; break;
        case 3: s_colors.ansiYellow = clean; break;
        case 4: s_colors.ansiBlue = clean; break;
        case 5: s_colors.ansiMagenta = clean; break;
        case 6: s_colors.ansiCyan = clean; break;
        case 7: s_colors.ansiWhite = clean; break;
        case 8: s_colors.ansiBrightBlack = clean; break;
        case 9: s_colors.ansiBrightRed = clean; break;
        case 10: s_colors.ansiBrightGreen = clean; break;
        case 11: s_colors.ansiBrightYellow = clean; break;
        case 12: s_colors.ansiBrightBlue = clean; break;
        case 13: s_colors.ansiBrightMagenta = clean; break;
        case 14: s_colors.ansiBrightCyan = clean; break;
        case 15: s_colors.ansiBrightWhite = clean; break;
        default: break;
    }
}

} // namespace NiceTerm
