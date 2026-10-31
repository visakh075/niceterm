#include <QCoreApplication>
#include <QTest>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include "../src/ui/Theme.h"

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
    }

    void testLoadThemeFallbackWhenNotPresent() {
        // If theme file is not present, loadTheme returns false and retains built-in defaults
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

        bool ok = Theme::loadFromJson(json);
        QVERIFY(ok);

        const auto& c = Theme::colors();
        // Overridden keys
        QCOMPARE(c.bgBase, QString("#0d1117"));
        QCOMPARE(c.accentBlue, QString("#58a6ff"));
        QCOMPARE(c.statusGreen, QString("#3fb950"));

        // Unmodified keys remain at default
        QCOMPARE(c.bgSurface, QString("#202023"));
        QCOMPARE(c.statusRed, QString("#ef4444"));
    }

    void testToJsonAndReset() {
        QJsonObject customJson;
        customJson["bgBase"] = "#000000";
        Theme::loadFromJson(customJson);
        QCOMPARE(Theme::colors().bgBase, QString("#000000"));

        QJsonObject exported = Theme::toJson();
        QVERIFY(exported.contains("bgBase"));
        QCOMPARE(exported["bgBase"].toString(), QString("#000000"));
        QVERIFY(exported.contains("accentBlue"));

        // Reset to default
        Theme::resetToDefault();
        QCOMPARE(Theme::colors().bgBase, QString("#18181b"));
    }

    void testSaveAndLoadThemeFile() {
        QString testFile = QDir::tempPath() + "/niceterm_unit_test_theme.json";
        QFile::remove(testFile);

        // Customize color and save
        QJsonObject json;
        json["bgBase"] = "#1a1b26";
        json["accentBlue"] = "#7aa2f7";
        Theme::loadFromJson(json);

        bool saved = Theme::saveTheme(testFile);
        QVERIFY(saved);
        QVERIFY(QFile::exists(testFile));

        // Reset to default
        Theme::resetToDefault();
        QCOMPARE(Theme::colors().bgBase, QString("#18181b"));

        // Load saved theme
        bool loaded = Theme::loadTheme(testFile);
        QVERIFY(loaded);
        QCOMPARE(Theme::colors().bgBase, QString("#1a1b26"));
        QCOMPARE(Theme::colors().accentBlue, QString("#7aa2f7"));

        QFile::remove(testFile);
    }

    void testDarkStyleSheetGeneration() {
        QString qss = Theme::getDarkStyleSheet();
        QVERIFY(!qss.isEmpty());
        QVERIFY(qss.contains("QMainWindow"));
        QVERIFY(qss.contains("QPushButton"));
        QVERIFY(qss.contains("QComboBox"));
        QVERIFY(qss.contains("QSpinBox"));
        QVERIFY(qss.contains("QGroupBox"));
        QVERIFY(qss.contains("QCheckBox"));
        QVERIFY(qss.contains("QLineEdit"));
        QVERIFY(qss.contains("QTabBar"));
        QVERIFY(qss.contains("QScrollBar"));

        // Verify status dot styles match theme colors
        QString dotConn = Theme::statusDotStyle(StatusState::Connected);
        QVERIFY(dotConn.contains(Theme::colors().statusGreen));

        QString dotDisconn = Theme::statusDotStyle(StatusState::Disconnected);
        QVERIFY(dotDisconn.contains(Theme::colors().statusRed));
    }
};

QTEST_MAIN(TestTheme)
#include "test_theme.moc"

