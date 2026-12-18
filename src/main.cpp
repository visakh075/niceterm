#include <QApplication>
#include <QStyleFactory>
#include <QToolTip>
#include <QPushButton>
#include <QEvent>
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/IconHelper.h"
#include "core/AppConfig.h"
#include "core/AppLogger.h"
#include "Version.h"

int main(int argc, char* argv[]) {
    // High-DPI attributes must be set prior to QApplication construction (Qt 5 only; enabled by default in Qt 6)
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
#endif
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName("NiceTerm");
    app.setApplicationVersion(NICETERM_VERSION_STRING);
    app.setOrganizationName("NiceTerm");
    app.setWindowIcon(NiceTerm::IconHelper::appIcon());

    // Initialize central AppConfig from ~/.niceterm/app_config.json
    NiceTerm::AppConfig::instance().load();
    NiceTerm::AppLogger::install();

    // 1. Try loading persistent theme settings from theme.json (contains user-customized palette, geometry, and fonts)
    bool themeLoaded = NiceTerm::Theme::loadTheme();
    if (!themeLoaded) {
        // 2. If no saved theme.json exists, apply the preset from AppConfig
        if (!NiceTerm::AppConfig::instance().theme.isEmpty()) {
            NiceTerm::Theme::applyPreset(NiceTerm::AppConfig::instance().theme);
        } else {
            NiceTerm::Theme::applyPreset(NiceTerm::ThemePreset::NiceTermDark);
        }
    } else {
        // Harmonize AppConfig fonts with loaded theme
        if (!NiceTerm::Theme::colors().terminalFontFamily.isEmpty()) {
            NiceTerm::AppConfig::instance().font.terminalFontFamily = NiceTerm::Theme::colors().terminalFontFamily;
        }
        if (NiceTerm::Theme::colors().terminalFontSize > 0) {
            NiceTerm::AppConfig::instance().font.terminalFontSize = NiceTerm::Theme::colors().terminalFontSize;
        }
        if (!NiceTerm::Theme::colors().fontFamily.isEmpty()) {
            NiceTerm::AppConfig::instance().font.guiFontFamily = NiceTerm::Theme::colors().fontFamily;
        }
        NiceTerm::AppConfig::instance().save();
    }

    // Set consistent application GUI font across all windows and controls
    app.setFont(NiceTerm::Theme::defaultGuiFont());
    QFont tipFont = NiceTerm::Theme::defaultGuiFont();
    tipFont.setPointSize(qMax(8, tipFont.pointSize() > 0 ? tipFont.pointSize() - 1 : 9));
    QToolTip::setFont(tipFont);

    // Use cross-platform Fusion style to prevent native GTK/X11 rendering glitches (e.g. black tab backgrounds)
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setStyleSheet(NiceTerm::Theme::getDarkStyleSheet());

    // Add a clean space between icon and text on all QPushButtons application-wide
    class ButtonIconSpacingFilter : public QObject {
    public:
        using QObject::QObject;
        bool eventFilter(QObject* obj, QEvent* event) override {
            if (event->type() == QEvent::Polish || event->type() == QEvent::DynamicPropertyChange) {
                if (auto* btn = qobject_cast<QPushButton*>(obj)) {
                    if (!btn->icon().isNull() && !btn->text().isEmpty() && !btn->text().startsWith(' ')) {
                        btn->setText(' ' + btn->text());
                    }
                }
            }
            return QObject::eventFilter(obj, event);
        }
    };
    app.installEventFilter(new ButtonIconSpacingFilter(&app));

    NiceTerm::MainWindow window;
    window.show();

    return app.exec();
}

