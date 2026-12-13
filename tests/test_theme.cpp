#include <QCoreApplication>
#include <QTest>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include "../src/ui/Theme.h"
#include "../src/ui/IconHelper.h"
#include "../src/ui/SessionNavigator.h"
#include "../src/ui/TabManager.h"
#include "../src/ui/WelcomeWidget.h"
#include "../src/ui/PreferencesDialog.h"
#include "../src/ui/MainWindow.h"
#include "../src/terminal/TerminalWidget.h"
#include <QScrollArea>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QMenuBar>
#include <QPushButton>

using namespace NiceTerm;

class TestTheme : public QObject {
    Q_OBJECT
private slots:
    void init() {
        Theme::resetToDefault();
    }

    void cleanup() {
        Theme::resetToDefault();
    }

    void testDefaultColors() {
        const auto& c = Theme::colors();
        QCOMPARE(c.bgBase, QString("#18181b"));
        QCOMPARE(c.bgSurface, QString("#202023"));
        QCOMPARE(c.bgElevated, QString("#27272a"));
        QCOMPARE(c.bgActive, QString("#121214"));
        QCOMPARE(c.accentBlue, QString("#3b82f6"));
        QCOMPARE(c.statusGreen, QString("#22c55e"));
        QCOMPARE(c.statusRed, QString("#ef4444"));

        // Default feels
        QCOMPARE(c.terminalFontFamily, QString("Monospace"));
        QCOMPARE(c.terminalFontSize, 11);
        QCOMPARE(c.borderRadius, QString("4px"));
        QVERIFY(Theme::isDarkTheme());
    }

    void testLoadThemeFallbackWhenNotPresent() {
        bool loaded = Theme::loadTheme("/nonexistent/dir/theme.json");
        QCOMPARE(loaded, false);

        const auto& c = Theme::colors();
        QCOMPARE(c.bgBase, QString("#18181b"));
        QCOMPARE(c.accentBlue, QString("#3b82f6"));
    }

    void testLoadFromJsonPartialOverrides() {
        QJsonObject json;
        json["bgBase"] = "#0d1117";
        json["accentBlue"] = "#58a6ff";
        json["statusGreen"] = "#3fb950";
        json["fontFamily"] = "Fira Code";
        json["terminalFontSize"] = 13;

        bool ok = Theme::loadFromJson(json);
        QVERIFY(ok);

        const auto& c = Theme::colors();
        QCOMPARE(c.bgBase, QString("#0d1117"));
        QCOMPARE(c.accentBlue, QString("#58a6ff"));
        QCOMPARE(c.statusGreen, QString("#3fb950"));
        QCOMPARE(c.fontFamily, QString("Fira Code"));
        QCOMPARE(c.terminalFontSize, 13);

        // Unmodified keys remain at default
        QCOMPARE(c.bgSurface, QString("#202023"));
        QCOMPARE(c.statusRed, QString("#ef4444"));
    }

    void testToJsonAndReset() {
        QJsonObject customJson;
        customJson["bgBase"] = "#000000";
        customJson["borderRadius"] = "8px";
        Theme::loadFromJson(customJson);
        QCOMPARE(Theme::colors().bgBase, QString("#000000"));
        QCOMPARE(Theme::colors().borderRadius, QString("8px"));

        QJsonObject exported = Theme::toJson();
        QVERIFY(exported.contains("bgBase"));
        QCOMPARE(exported["bgBase"].toString(), QString("#000000"));
        QCOMPARE(exported["borderRadius"].toString(), QString("8px"));
        QVERIFY(exported.contains("accentBlue"));

        // Reset to default
        Theme::resetToDefault();
        QCOMPARE(Theme::colors().bgBase, QString("#18181b"));
        QCOMPARE(Theme::colors().borderRadius, QString("4px"));
    }

    void testPresetPalettes() {
        // Arc Dark
        Theme::applyPreset(ThemePreset::ArcDark);
        QCOMPARE(Theme::colors().bgBase, QString("#2f343f"));
        QCOMPARE(Theme::colors().accentBlue, QString("#5294e2"));
        QCOMPARE(Theme::colors().iconTheme, QString("auto"));
        QVERIFY(Theme::isDarkTheme());

        // Arc Light
        Theme::applyPreset("arc-light");
        QCOMPARE(Theme::colors().bgBase, QString("#f5f6f7"));
        QCOMPARE(Theme::colors().textPrimary, QString("#2f343f"));
        QCOMPARE(Theme::colors().accentBlue, QString("#5294e2"));
        QCOMPARE(Theme::colors().iconTheme, QString("auto"));
        QVERIFY(!Theme::isDarkTheme());

        // Nord Dark
        Theme::applyPreset(ThemePreset::NordDark);
        QCOMPARE(Theme::colors().bgBase, QString("#2e3440"));
        QCOMPARE(Theme::colors().accentBlue, QString("#88c0d0"));
        QCOMPARE(Theme::colors().statusGreen, QString("#a3be8c"));
        QVERIFY(Theme::isDarkTheme());

        // Nord Light
        Theme::applyPreset("nord-light");
        QCOMPARE(Theme::colors().bgBase, QString("#eceff4"));
        QCOMPARE(Theme::colors().textPrimary, QString("#2e3440"));
        QCOMPARE(Theme::colors().accentBlue, QString("#5e81ac"));
        QVERIFY(!Theme::isDarkTheme());

        // Available presets list
        QStringList presets = Theme::availablePresets();
        QVERIFY(presets.contains("arc-dark"));
        QVERIFY(presets.contains("arc-light"));
        QVERIFY(presets.contains("nord-dark"));
        QVERIFY(presets.contains("nord-light"));
        QVERIFY(presets.contains("niceterm-dark"));
    }

    void testFeelsCustomization() {
        // Test setFeels API
        Theme::setFeels("Ubuntu", "14px", "JetBrains Mono", 12, "accent", "6px");
        QCOMPARE(Theme::colors().fontFamily, QString("Ubuntu"));
        QCOMPARE(Theme::colors().fontSize, QString("14px"));
        QCOMPARE(Theme::colors().terminalFontFamily, QString("JetBrains Mono"));
        QCOMPARE(Theme::colors().terminalFontSize, 12);
        QCOMPARE(Theme::colors().iconTheme, QString("accent"));
        QCOMPARE(Theme::colors().borderRadius, QString("6px"));

        QFont termFont = Theme::defaultTerminalFont();
        QCOMPARE(termFont.family(), QString("JetBrains Mono"));
        QCOMPARE(termFont.pointSize(), 12);

        QFont guiFont = Theme::defaultGuiFont();
        QCOMPARE(guiFont.family(), QString("Ubuntu"));
        QCOMPARE(guiFont.pointSize(), 14);

        // Test individual mutators
        Theme::setFontFamily("Roboto");
        QCOMPARE(Theme::colors().fontFamily, QString("Roboto"));

        Theme::setBorderRadius("10px");
        QCOMPARE(Theme::colors().borderRadius, QString("10px"));

        Theme::setTerminalFont("Hack", 13);
        QCOMPARE(Theme::colors().terminalFontFamily, QString("Hack"));
        QCOMPARE(Theme::colors().terminalFontSize, 13);

        Theme::setFontWeight("bold");
        QCOMPARE(Theme::colors().fontWeight, QString("bold"));
        QCOMPARE(Theme::defaultGuiFont().weight(), QFont::Bold);

        Theme::setTerminalLineSpacing(1.25);
        QCOMPARE(Theme::colors().terminalLineSpacing, 1.25);
    }

    void testIconThemeResolution() {
        // Dark theme default
        Theme::applyPreset(ThemePreset::NiceTermDark);
        QCOMPARE(Theme::defaultIconColor().isValid(), true);

        // Accent icon theme
        Theme::setIconTheme("accent");
        QCOMPARE(Theme::defaultIconColor(), QColor(Theme::colors().accentBlue));

        // Light icon theme
        Theme::setIconTheme("light");
        QCOMPARE(Theme::defaultIconColor(), QColor("#eceff4"));

        // Dark icon theme
        Theme::setIconTheme("dark");
        QCOMPARE(Theme::defaultIconColor(), QColor("#2e3440"));

        // IconHelper resolves invalid/default color to active theme icon color
        QColor resolved = IconHelper::resolveColor(QColor());
        QCOMPARE(resolved, Theme::defaultIconColor());

        // Verify IconHelper renders non-null icon
        QIcon tabIcon = IconHelper::newTabIcon();
        QVERIFY(!tabIcon.isNull());
    }

    void testBundledThemeFiles() {
        // Check all 5 files in themes/
        QString themesDir = QDir::currentPath() + "/themes";
        if (!QDir(themesDir).exists()) {
            themesDir = QCoreApplication::applicationDirPath() + "/themes";
        }
        if (!QDir(themesDir).exists()) {
            themesDir = QString(SOURCE_DIR) + "/themes";
        }

        const QStringList themeFiles = {
            "arc-dark.json",
            "arc-light.json",
            "nord-dark.json",
            "nord-light.json",
            "niceterm-dark.json"
        };

        for (const QString& file : themeFiles) {
            QString path = themesDir + "/" + file;
            if (!QFile::exists(path)) {
                // Try current workspace path directly
                path = "/home/hermit/codebase/niceterm/themes/" + file;
            }
            QVERIFY2(QFile::exists(path), qPrintable(QString("Missing theme file: %1").arg(path)));

            Theme::resetToDefault();
            bool ok = Theme::loadTheme(path);
            QVERIFY2(ok, qPrintable(QString("Failed to load theme file: %1").arg(path)));

            QString qss = Theme::getDarkStyleSheet();
            QVERIFY(!qss.isEmpty());
            QVERIFY(qss.contains("QMainWindow"));
            QVERIFY(qss.contains(Theme::colors().fontFamily));
        }
    }

    void testDarkStyleSheetGeneration() {
        Theme::applyPreset(ThemePreset::ArcDark);
        Theme::setBorderRadius("5px");
        QString qss = Theme::getDarkStyleSheet();
        QVERIFY(!qss.isEmpty());
        QVERIFY(qss.contains("QMainWindow"));
        QVERIFY(qss.contains("QPushButton"));
        QVERIFY(qss.contains("border-radius: 5px;"));
        QVERIFY(qss.contains(Theme::colors().bgBase));
        QVERIFY(qss.contains(Theme::colors().accentBlue));
        QVERIFY(qss.contains("sessionNavigator"));
        QVERIFY(qss.contains("navigatorTitle"));
        QVERIFY(qss.contains("paneTitle"));
        QVERIFY(qss.contains("terminalHeader"));
        QVERIFY(qss.contains("QTableWidget"));
        QVERIFY(qss.contains("QHeaderView"));
        QVERIFY(qss.contains("QProgressBar"));

        // Verify status dot styles match theme colors
        QString dotConn = Theme::statusDotStyle(StatusState::Connected);
        QVERIFY(dotConn.contains(Theme::colors().statusGreen));

        QString dotDisconn = Theme::statusDotStyle(StatusState::Disconnected);
        QVERIFY(dotDisconn.contains(Theme::colors().statusRed));

        // Verify tab/pane title styles
        QString titleActive = Theme::paneTitleStyle(true);
        QVERIFY(titleActive.contains(Theme::colors().textPrimary));
        QVERIFY(titleActive.contains(Theme::colors().fontFamily));

        QString titleInactive = Theme::paneTitleStyle(false);
        QVERIFY(titleInactive.contains(Theme::colors().textMuted));

        QString navTitle = Theme::navigatorTitleStyle();
        QVERIFY(navTitle.contains(Theme::colors().textMuted));
        QVERIFY(navTitle.contains(Theme::colors().fontFamily));
    }

    void testTabTitleAndNavigatorThemeUpdates() {
        Theme::applyPreset(ThemePreset::ArcLight);
        QCOMPARE(Theme::isDarkTheme(), false);

        // Test Navigator theme update
        SessionNavigator nav;
        nav.applyTheme();
        auto addBtn = nav.findChild<QToolButton*>("navigatorAddButton");
        QVERIFY(addBtn != nullptr);
        QVERIFY(!addBtn->icon().isNull());
        auto refreshBtn = nav.findChild<QToolButton*>("navigatorRefreshButton");
        QVERIFY(refreshBtn != nullptr);
        QVERIFY(!refreshBtn->icon().isNull());

        // Test TabManager and Pane theme update
        TabManager tm;
        SessionConfig cfg;
        cfg.name = "My Tab";
        cfg.protocol = "Mock";
        auto container = tm.createTabWithSession(cfg);
        QVERIFY(container != nullptr);

        auto pane = tm.activePane();
        QVERIFY(pane != nullptr);
        pane->setActivePane(true);

        auto paneTitle = pane->findChild<QLabel*>("paneTitle");
        QVERIFY(paneTitle != nullptr);
        // Active pane title must reflect ArcLight textPrimary (#2f343f)
        QVERIFY(paneTitle->styleSheet().contains(Theme::colors().textPrimary));

        // Inactive pane title must reflect ArcLight textMuted (#6e7582)
        pane->setActivePane(false);
        QVERIFY(paneTitle->styleSheet().contains(Theme::colors().textMuted));

        // Switch theme to Nord Dark and verify live applyTheme
        Theme::applyPreset(ThemePreset::NordDark);
        QCOMPARE(Theme::isDarkTheme(), true);
        nav.applyTheme();
        tm.applyTheme();

        pane->setActivePane(true);
        // Active pane title must now reflect NordDark textPrimary (#eceff4)
        QVERIFY(paneTitle->styleSheet().contains(Theme::colors().textPrimary));
        QVERIFY(!addBtn->icon().isNull());
        QVERIFY(!refreshBtn->icon().isNull());
    }

    void testIconContrastAndTabIcons() {
        const std::vector<ThemePreset> presets = {
            ThemePreset::NiceTermDark,
            ThemePreset::ArcDark,
            ThemePreset::ArcLight,
            ThemePreset::NordDark,
            ThemePreset::NordLight
        };

        for (auto preset : presets) {
            Theme::applyPreset(preset);
            QColor iconCol = Theme::defaultIconColor();
            QColor bgCol(Theme::colors().bgBase);
            int diff = std::abs(iconCol.lightness() - bgCol.lightness());
            QVERIFY2(diff > 40, qPrintable(QString("Low contrast for preset %1: icon lightness %2 vs bg lightness %3")
                .arg(Theme::presetToString(preset)).arg(iconCol.lightness()).arg(bgCol.lightness())));
        }

        // Test TabManager tab icons for protocols
        TabManager tm;
        SessionConfig cfgSsh;
        cfgSsh.name = "SSH Server";
        cfgSsh.protocol = "SSH";
        tm.createTabWithSession(cfgSsh);

        SessionConfig cfgSerial;
        cfgSerial.name = "Serial Port";
        cfgSerial.protocol = "Serial";
        tm.createTabWithSession(cfgSerial);

        QCOMPARE(tm.count(), 2);
        QVERIFY(!tm.tabIcon(0).isNull());
        QVERIFY(!tm.tabIcon(1).isNull());

        auto close0 = tm.tabCloseButton(0);
        QVERIFY(close0 != nullptr);
        QVERIFY(!close0->icon().isNull());

        // Apply light preset and check icons are updated
        Theme::applyPreset(ThemePreset::ArcLight);
        tm.applyTheme();
        QVERIFY(!tm.tabIcon(0).isNull());
        QVERIFY(!tm.tabIcon(1).isNull());
        QVERIFY(!close0->icon().isNull());
    }

    void testThemeExampleFileWithFontConfig() {
        QString examplePath = QFINDTESTDATA("theme.json.example");
        if (examplePath.isEmpty()) {
            examplePath = QFINDTESTDATA("../theme.json.example");
        }
        QVERIFY(!examplePath.isEmpty());
        QVERIFY(QFile::exists(examplePath));

        Theme::resetToDefault();
        bool ok = Theme::loadTheme(examplePath);
        QVERIFY(ok);

        const auto& c = Theme::colors();
        QCOMPARE(c.fontWeight, QString("normal"));
        QCOMPARE(c.terminalLineSpacing, 1.0);
        QVERIFY(!c.fontFamily.isEmpty());
        QVERIFY(!c.terminalFontFamily.isEmpty());
        QCOMPARE(c.terminalFontSize, 11);

        QFont guiFont = Theme::defaultGuiFont();
        QVERIFY(!guiFont.family().isEmpty());

        QFont termFont = Theme::defaultTerminalFont();
        QCOMPARE(termFont.styleHint(), QFont::Monospace);
    }

    void testTerminalCustomizationAndAnsiPalette() {
        Theme::resetToDefault();
        QCOMPARE(Theme::terminalBgColor(), QColor("#121214"));
        QCOMPARE(Theme::terminalFgColor(), QColor("#d4d4d8"));
        QCOMPARE(Theme::terminalCursorColor(), QColor("#3b82f6"));
        QCOMPARE(Theme::terminalCursorShape(), QString("Block"));
        QCOMPARE(Theme::terminalCursorBlink(), true);

        // Customize terminal colors and attributes
        Theme::setTerminalColors("#1a1b26", "#c0caf5", "#7aa2f7", "#33467c", "Bar", 0);
        QCOMPARE(Theme::terminalBgColor(), QColor("#1a1b26"));
        QCOMPARE(Theme::terminalFgColor(), QColor("#c0caf5"));
        QCOMPARE(Theme::terminalCursorColor(), QColor("#7aa2f7"));
        QCOMPARE(Theme::terminalCursorShape(), QString("Bar"));
        QCOMPARE(Theme::terminalCursorBlink(), false);

        // Customize ANSI Palette
        Theme::setAnsiColor(1, "#f7768e");
        QCOMPARE(Theme::ansiColorHex(1), QString("#f7768e"));
        QCOMPARE(Theme::ansiColor(1), QColor("#f7768e").rgb());

        // Solarized Dark preset checks
        Theme::applyPreset("solarized-dark");
        QCOMPARE(Theme::terminalBgColor(), QColor("#002b36"));
        QCOMPARE(Theme::terminalFgColor(), QColor("#839496"));
        QCOMPARE(Theme::ansiColorHex(1), QString("#dc322f"));

        // Dracula preset checks
        Theme::applyPreset("dracula");
        QCOMPARE(Theme::terminalBgColor(), QColor("#282a36"));
        QCOMPARE(Theme::terminalFgColor(), QColor("#f8f8f2"));
        QCOMPARE(Theme::ansiColorHex(1), QString("#ff5555"));
    }

    void testWelcomeWidgetTheming() {
        Theme::resetToDefault();
        WelcomeWidget welcome;
        // Verify default dark background is applied
        QVERIFY(welcome.styleSheet().contains(Theme::colors().bgBase));

        // Switch to Arc Light theme
        Theme::applyPreset("arc-light");
        QVERIFY(!Theme::isDarkTheme());

        welcome.applyTheme();
        // Verify WelcomeWidget updated to light theme background and textPrimary
        QVERIFY(welcome.styleSheet().contains(Theme::colors().bgBase));
        QCOMPARE(Theme::colors().bgBase, QString("#f5f6f7"));

        // Switch to Nord Dark theme and verify TabManager propagates theme to WelcomeWidget
        Theme::applyPreset("nord-dark");
        TabManager tm;
        auto w = tm.showWelcomeTab();
        QVERIFY(w != nullptr);
        QVERIFY(w->styleSheet().contains(Theme::colors().bgBase));

        Theme::applyPreset("solarized-dark");
        tm.applyTheme();
        QVERIFY(w->styleSheet().contains(Theme::colors().bgBase));
        QCOMPARE(Theme::colors().bgBase, QString("#002b36"));

        // Verify appearance fontFamily and fontSize propagate into WelcomeWidget
        QJsonObject customFont;
        customFont["fontFamily"] = "Inter";
        customFont["fontSize"] = "14px";
        customFont["borderRadius"] = "8px";
        Theme::loadFromJson(customFont);
        w->applyTheme();
        QVERIFY(w->styleSheet().contains("Inter"));
        QCOMPARE(w->font().family(), QString("Inter"));
    }

    void testWelcomeShortcutsNotClipped() {
        Theme::applyPreset("arc-dark");
        WelcomeWidget welcome;
        welcome.resize(1200, 800);
        welcome.show();
        QApplication::processEvents();

        auto shortcutsSection = welcome.findChild<QFrame*>("shortcutsSection");
        QVERIFY(shortcutsSection != nullptr);
        const auto labels = shortcutsSection->findChildren<QLabel*>();
        QVERIFY(!labels.isEmpty());
        for (QLabel* lbl : labels) {
            QVERIFY2(lbl->width() >= lbl->sizeHint().width(),
                     qPrintable(QString("Label '%1' clipped: width=%2 < sizeHint=%3")
                                    .arg(lbl->text())
                                    .arg(lbl->width())
                                    .arg(lbl->sizeHint().width())));
        }
    }

    void testTerminalBackgroundConsistency() {
        Theme::applyPreset("arc-dark");
        TerminalWidget term;
        SessionConfig cfg;
        term.applyConfig(cfg);
        term.resize(1200, 750);
        QApplication::processEvents();
        term.appendData("Connecting to test...\r\n");

        QImage img = term.grab().toImage();
        // Sample background pixel in empty area below text (rows > 24) and in space after text (cols > 80)
        QColor emptyBg = img.pixelColor(900, 600);
        QColor rowBg = img.pixelColor(900, 5);
        QColor expected = Theme::terminalBgColor();
        qDebug() << "expected:" << expected << "emptyBg:" << emptyBg << "rowBg:" << rowBg;
        QCOMPARE(emptyBg, expected);
        QCOMPARE(rowBg, expected);
    }

    void testPreferencesDialogTheming() {
        Theme::applyPreset("arc-dark");
        qApp->setStyleSheet(Theme::getStyleSheet());
        PreferencesDialog dlg(nullptr, PreferencesTab::Terminal);
        dlg.show();
        QApplication::processEvents();

        auto tabWidget = dlg.findChild<QTabWidget*>();
        QVERIFY(tabWidget != nullptr);
        QWidget* currentTab = tabWidget->currentWidget();
        QVERIFY(currentTab != nullptr);

        // Verify UI Preview lives inside Appearance tab (1) and Terminal Preview inside Terminal tab (2)
        QWidget* generalTab = tabWidget->widget(0);
        QWidget* appearanceTab = tabWidget->widget(1);
        QWidget* terminalTab = tabWidget->widget(2);
        QWidget* loggingTab = tabWidget->widget(3);
        auto hasGroupTitled = [](QWidget* root, const QString& title) {
            for (QGroupBox* gb : root->findChildren<QGroupBox*>()) {
                if (gb->title() == title) return true;
            }
            return false;
        };
        QVERIFY(!hasGroupTitled(generalTab, "Real-Time UI Preview"));
        QVERIFY(!hasGroupTitled(generalTab, "Real-Time Terminal Viewport Preview"));
        QVERIFY(hasGroupTitled(appearanceTab, "Real-Time UI Preview"));
        QVERIFY(!hasGroupTitled(appearanceTab, "Real-Time Terminal Viewport Preview"));
        QVERIFY(hasGroupTitled(terminalTab, "Real-Time Terminal Viewport Preview"));
        QVERIFY(!hasGroupTitled(terminalTab, "Real-Time UI Preview"));
        QVERIFY(!hasGroupTitled(loggingTab, "Real-Time UI Preview"));
        QVERIFY(!hasGroupTitled(loggingTab, "Real-Time Terminal Viewport Preview"));

        // Sample the rendered tab pane background behind the scroll area
        auto scroll = currentTab->findChild<QScrollArea*>();
        QVERIFY(scroll != nullptr);
        QImage tabImg = tabWidget->grab().toImage();
        QPoint samplePt = scroll->mapTo(tabWidget, QPoint(4, 4));
        QColor bgPixel = tabImg.pixelColor(samplePt);
        QColor expectedTabBg(Theme::colors().bgActive);
        QCOMPARE(bgPixel, expectedTabBg);

        // Verify QDoubleSpinBox has dark surface background rather than white
        auto doubleSpin = currentTab->findChild<QDoubleSpinBox*>();
        QVERIFY(doubleSpin != nullptr);
        QImage spinImg = doubleSpin->grab().toImage();
        QColor spinPixel = spinImg.pixelColor(4, 4);
        QVERIFY2(spinPixel.lightness() < 100,
                 qPrintable(QString("QDoubleSpinBox background too light: %1").arg(spinPixel.name())));

        // Verify OK primaryButton uses current theme's accentBlueDark
        auto okBtn = dlg.findChild<QPushButton*>("primaryButton");
        QVERIFY(okBtn != nullptr);
        QImage okImg = okBtn->grab().toImage();
        QColor okPixel = okImg.pixelColor(4, 4);
        QCOMPARE(okPixel, QColor(Theme::colors().accentBlueDark));
    }

    void testMainWindowPreferencesCancelAndMenu() {
        Theme::applyPreset("arc-dark");
        qApp->setStyleSheet(Theme::getStyleSheet());

        MainWindow win;
        win.show();
        QApplication::processEvents();

        // Verify Preferences... appears only once in the menu bar
        int prefCount = 0;
        for (QAction* menuAct : win.menuBar()->actions()) {
            if (QMenu* m = menuAct->menu()) {
                for (QAction* act : m->actions()) {
                    if (act->text().contains("Preferences")) {
                        ++prefCount;
                    }
                }
            }
        }
        QCOMPARE(prefCount, 1);

        // Open Preferences, Apply Live, then Cancel, destroy dialog, and flush queued applyCurrentTheme()
        {
            PreferencesDialog dlg(&win, PreferencesTab::Appearance);
            QObject::connect(&dlg, SIGNAL(preferencesApplied()),
                             &win, SLOT(applyCurrentTheme()), Qt::QueuedConnection);
            dlg.show();
            QApplication::processEvents();

            QPushButton* applyLiveBtn = nullptr;
            QPushButton* cancelBtn = nullptr;
            for (QPushButton* btn : dlg.findChildren<QPushButton*>()) {
                if (btn->text() == "Apply Live") applyLiveBtn = btn;
                if (btn->text() == "Cancel") cancelBtn = btn;
            }
            QVERIFY(applyLiveBtn != nullptr);
            QVERIFY(cancelBtn != nullptr);

            applyLiveBtn->click();
            QApplication::processEvents();
            cancelBtn->click();
        }
        QApplication::processEvents();
    }
};

QTEST_MAIN(TestTheme)
#include "test_theme.moc"
