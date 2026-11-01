#include <QApplication>
#include <QStyleFactory>
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/IconHelper.h"
#include "core/AppConfig.h"

int main(int argc, char* argv[]) {
    // High-DPI attributes must be set prior to QApplication construction
#if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif

    QApplication app(argc, argv);
    app.setApplicationName("NiceTerm");
    app.setApplicationVersion("1.0.0");
    app.setOrganizationName("NiceTerm");
    app.setWindowIcon(NiceTerm::IconHelper::appIcon());

    // Initialize central AppConfig from ~/.niceterm/app_config.json
    NiceTerm::AppConfig::instance().load();
    if (!NiceTerm::AppConfig::instance().theme.isEmpty()) {
        NiceTerm::Theme::applyPreset(NiceTerm::AppConfig::instance().theme);
    } else {
        NiceTerm::Theme::loadTheme();
    }

    // Use cross-platform Fusion style to prevent native GTK/X11 rendering glitches (e.g. black tab backgrounds)
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setStyleSheet(NiceTerm::Theme::getDarkStyleSheet());

    NiceTerm::MainWindow window;
    window.show();

    return app.exec();
}

