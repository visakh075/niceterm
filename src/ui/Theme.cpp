#include "Theme.h"

namespace NiceTerm {

QString Theme::getDarkStyleSheet() {
    return R"(
        QMainWindow, QDialog {
            background-color: #18181b;
            color: #e4e4e7;
        }
        QWidget {
            color: #e4e4e7;
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
            font-size: 12px;
        }
        QLabel {
            background: transparent;
            background-color: transparent;
            color: #e4e4e7;
        }
        QMenuBar {
            background-color: #18181b;
            color: #a1a1aa;
            border-bottom: 1px solid #27272a;
            padding: 2px 6px;
            font-size: 12px;
        }
        QMenuBar::item {
            padding: 4px 8px;
            border-radius: 4px;
            background: transparent;
        }
        QMenuBar::item:selected {
            background-color: #27272a;
            color: #ffffff;
        }
        QMenu {
            background-color: #202023;
            color: #e4e4e7;
            border: 1px solid #3f3f46;
            border-radius: 6px;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 24px 6px 12px;
            border-radius: 4px;
        }
        QMenu::item:selected {
            background-color: #2563eb;
            color: #ffffff;
        }
        QMenu::separator {
            height: 1px;
            background-color: #27272a;
            margin: 4px 0;
        }
        QToolBar {
            background-color: #18181b;
            border-bottom: 1px solid #27272a;
            spacing: 4px;
            padding: 2px 6px;
        }
        QToolBar::separator {
            width: 1px;
            background-color: #27272a;
            margin: 4px 6px;
        }
        QToolButton {
            background-color: transparent;
            color: #e4e4e7;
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
            background-color: #18181b;
        }
        QTabWidget::pane {
            border: 1px solid #27272a;
            background-color: #121214;
            top: -1px;
        }
        QTabWidget::tab-bar {
            left: 0px;
        }
        QTabBar {
            background-color: #18181b;
            qproperty-drawBase: 0;
            border: none;
        }
        QTabBar::tab {
            background-color: #202023;
            color: #a1a1aa;
            border: 1px solid #27272a;
            border-bottom: 1px solid #27272a;
            padding: 6px 14px 6px 12px;
            border-top-left-radius: 4px;
            border-top-right-radius: 4px;
            margin-right: 2px;
            font-size: 11px;
            font-weight: 500;
        }
        QTabBar::tab:selected {
            background-color: #121214;
            color: #ffffff;
            border: 1px solid #27272a;
            border-top: 2px solid #3b82f6;
            border-bottom: 1px solid #121214;
        }
        QTabBar::tab:hover:!selected {
            background-color: #27272a;
            color: #e4e4e7;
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
            background-color: #27272a;
        }
        QSplitter::handle:hover {
            background-color: #3b82f6;
        }
        QDockWidget {
            titlebar-close-icon: none;
            titlebar-normal-icon: none;
            color: #a1a1aa;
            font-size: 11px;
            font-weight: bold;
        }
        QDockWidget::title {
            background-color: #18181b;
            border-bottom: 1px solid #27272a;
            padding: 6px 8px;
            letter-spacing: 0.5px;
        }
        QTreeWidget {
            background-color: #18181b;
            color: #d4d4d8;
            border: 1px solid #27272a;
            border-radius: 4px;
            outline: none;
        }
        QTreeWidget::item {
            padding: 4px 2px;
            border-radius: 4px;
        }
        QTreeWidget::item:hover {
            background-color: rgba(255, 255, 255, 0.04);
        }
        QTreeWidget::item:selected {
            background-color: #27272a;
            color: #ffffff;
        }
        QLineEdit {
            background-color: #202023;
            color: #f4f4f5;
            border: 1px solid #3f3f46;
            border-radius: 4px;
            padding: 4px 8px;
            font-size: 11px;
        }
        QLineEdit:focus {
            border-color: #3b82f6;
        }
        QStatusBar {
            background-color: #18181b;
            color: #a1a1aa;
            border-top: 1px solid #27272a;
            font-size: 11px;
        }
        QScrollBar:vertical {
            background: #18181b;
            width: 8px;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: #3f3f46;
            min-height: 20px;
            border-radius: 4px;
        }
        QScrollBar::handle:vertical:hover {
            background: #52525b;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
    )";
}

QString Theme::statusDotStyle(StatusState state) {
    switch (state) {
    case StatusState::Connected:
        return QString("background-color: %1; border-radius: 4px;").arg(StatusGreen);
    case StatusState::Connecting:
        return QString("background-color: %1; border-radius: 4px;").arg(StatusYellow);
    case StatusState::Disconnected:
        return QString("background-color: %1; border-radius: 4px;").arg(StatusRed);
    case StatusState::Idle:
    default:
        return QString("background-color: %1; border-radius: 4px;").arg(StatusGray);
    }
}

QString Theme::paneHeaderStyle(bool active) {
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
        ).arg(BgHeaderActive, BorderActive, TextPrimary);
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
        ).arg(BgHeaderInactive, BorderHeader, TextMuted);
    }
}

QString Theme::paneBorderStyle(bool active) {
    if (active) {
        return QString("NiceTerm--TerminalPane, QWidget#terminalPane { border: 1px solid %1; border-radius: 4px; }")
            .arg(BorderActive);
    } else {
        return QString("NiceTerm--TerminalPane, QWidget#terminalPane { border: 1px solid %1; border-radius: 4px; }")
            .arg(BorderDefault);
    }
}

QString Theme::paneTitleStyle() {
    return QString("background: transparent; background-color: transparent; font-size: 11px; font-weight: 600; color: %1;").arg(TextPrimary);
}

QString Theme::paneIconStyle() {
    return "background: transparent; background-color: transparent; border: none;";
}

QString Theme::paneLogBadgeStyle() {
    return QString("background-color: %1; color: white; border-radius: 3px; padding: 1px 4px; font-size: 9px; font-weight: bold;")
        .arg(StatusRedHover);
}

QString Theme::paneTotpButtonStyle() {
    return QString("background-color: %1; color: %2; font-size: 10px; font-weight: bold; padding: 2px 6px; border-radius: 3px; border: 1px solid %3;")
        .arg(BadgeTotpBg, BadgeTotpText, BadgeTotpBorder);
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
    ).arg(StatusRedHover, StatusRedPressed);
}

QString Theme::tabCloseButtonStyle() {
    return QString(
        "QToolButton#tabCloseButton { border: none; background: transparent; border-radius: 3px; padding: 2px; margin-left: 4px; }"
        "QToolButton#tabCloseButton:hover { background-color: %1; color: #ffffff; }"
        "QToolButton#tabCloseButton:pressed { background-color: %2; }"
    ).arg(StatusRedHover, StatusRedPressed);
}

QString Theme::newTabButtonStyle() {
    return "QToolButton { border: none; background: transparent; border-radius: 3px; margin: 2px; }"
           "QToolButton:hover { background-color: rgba(255, 255, 255, 0.12); }";
}

QString Theme::navigatorTitleStyle() {
    return "font-size: 11px; font-weight: bold; color: #888888; letter-spacing: 0.5px;";
}

QString Theme::statusBarLabelStyle() {
    return QString("color: %1; font-size: 11px;").arg(TextSecondary);
}

QString Theme::statusBarMutedStyle() {
    return QString("color: %1; font-size: 11px; padding: 0 8px;").arg(TextMuted);
}

QString Theme::statusBarRecordingStyle(bool isRecording) {
    if (isRecording) {
        return QString("color: %1; font-weight: bold; font-size: 11px; padding: 0 8px;").arg(StatusRed);
    } else {
        return QString("color: %1; font-size: 11px; padding: 0 8px;").arg(TextMuted);
    }
}

QString Theme::authDialogTitleStyle() {
    return "font-size: 14px; font-weight: bold; color: #ffffff;";
}

QString Theme::authDialogHostStyle() {
    return QString("font-size: 11px; color: %1;").arg(TextMuted);
}

QString Theme::authDialogPromptStyle() {
    return QString("font-size: 12px; color: %1;").arg(TextSecondary);
}

QString Theme::authDialogCodeEditStyle() {
    return QString("font-size: 15px; font-weight: bold; padding: 8px 12px; letter-spacing: 2px; border: 1px solid %1; border-radius: 4px; background: %2; color: #ffffff;")
        .arg(BorderFocus, BgSurface);
}

QString Theme::authDialogTotpButtonStyle() {
    return QString("background-color: %1; color: white; padding: 6px 12px; font-weight: bold; border-radius: 4px;").arg(AccentBlueDark);
}

QString Theme::authDialogOkButtonStyle() {
    return QString("background-color: %1; color: white; font-weight: bold; padding: 6px 16px; border-radius: 4px;").arg(StatusGreen);
}

QString Theme::sessionDialogTotpPreviewStyle(bool isValid) {
    return isValid ? "font-weight: bold; color: #4ade80;" : "color: #ef4444;";
}

} // namespace NiceTerm

