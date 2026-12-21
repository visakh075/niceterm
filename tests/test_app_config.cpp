#include <QCoreApplication>
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include "../src/core/AppConfig.h"

using namespace NiceTerm;

class TestAppConfig : public QObject {
    Q_OBJECT
private slots:
    void testDefaults() {
        AppConfig cfg;
        QCOMPARE(cfg.theme, QString("NiceTerm Dark"));
        QCOMPARE(cfg.font.terminalFontFamily, QString("Monospace"));
        QCOMPARE(cfg.font.terminalFontSize, 11);
        QVERIFY(cfg.sessionConfigPath.endsWith("sessions.json"));
        QVERIFY(cfg.logging.defaultLogDirectory.endsWith("logs"));
        QCOMPARE(cfg.logging.defaultLogMode, QString("Plain"));
        QCOMPARE(cfg.logging.autoLog, false);
        QCOMPARE(cfg.logging.logAppend, true);
    }

    void testSaveAndLoad() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString testConfigPath = tempDir.path() + "/app_config.json";

        AppConfig cfg;
        cfg.theme = "Nord Light";
        cfg.font.terminalFontFamily = "Fira Code";
        cfg.font.terminalFontSize = 14;
        cfg.sessionConfigPath = tempDir.path() + "/custom_sessions.json";
        cfg.logging.defaultLogDirectory = tempDir.path() + "/custom_logs";
        cfg.logging.defaultLogMode = "Timestamped";
        cfg.logging.autoLog = true;
        cfg.logging.logAppend = false;

        QVERIFY(cfg.save(testConfigPath));
        QVERIFY(QFile::exists(testConfigPath));

        AppConfig loadedCfg;
        QVERIFY(loadedCfg.load(testConfigPath));
        QCOMPARE(loadedCfg.theme, QString("Nord Light"));
        QCOMPARE(loadedCfg.font.terminalFontFamily, QString("Fira Code"));
        QCOMPARE(loadedCfg.font.terminalFontSize, 14);
        QCOMPARE(loadedCfg.sessionConfigPath, tempDir.path() + "/custom_sessions.json");
        QCOMPARE(loadedCfg.logging.defaultLogDirectory, tempDir.path() + "/custom_logs");
        QCOMPARE(loadedCfg.logging.defaultLogMode, QString("Timestamped"));
        QCOMPARE(loadedCfg.logging.autoLog, true);
        QCOMPARE(loadedCfg.logging.logAppend, false);
    }

    void testPriorityResolution() {
        AppConfig cfg;
        cfg.logging.defaultLogDirectory = "/default/log/path";
        cfg.logging.defaultLogMode = "Plain";
        cfg.logging.defaultLogFileNamePattern = "%Y%M%D_%n.log";
        cfg.logging.autoLog = false;
        cfg.logging.logAppend = true;

        // When session does not specify, use app defaults
        QCOMPARE(cfg.resolveLogDirectory(""), QString("/default/log/path"));
        QCOMPARE(cfg.resolveLogMode(""), QString("Plain"));
        QCOMPARE(cfg.resolveLogFileNamePattern(""), QString("%Y%M%D_%n.log"));
        QCOMPARE(cfg.resolveAutoLog(false), false);
        QCOMPARE(cfg.resolveLogAppend(true), true);

        // When session DOES specify, session config overrides app defaults
        QCOMPARE(cfg.resolveLogDirectory("/custom/session/path"), QString("/custom/session/path"));
        QCOMPARE(cfg.resolveLogMode("Raw"), QString("Raw"));
        QCOMPARE(cfg.resolveLogFileNamePattern("custom_%n.log"), QString("custom_%n.log"));
        QCOMPARE(cfg.resolveAutoLog(true), true);
        QCOMPARE(cfg.resolveLogAppend(false), false);
    }

    void testSshBinaryResolution() {
        AppConfig cfg;
        QCOMPARE(cfg.sshBinaryMode, QString("System"));
        QCOMPARE(cfg.customSshPath, QString(""));

        // Default: 1st priority to system OpenSSH
        QString resolved = cfg.resolveSshBinary();
        QVERIFY(!resolved.isEmpty());
#ifndef Q_OS_WIN
        QVERIFY(resolved == "/usr/bin/ssh" || resolved == "ssh" || resolved.endsWith("ssh"));
#else
        QVERIFY(resolved.contains("ssh", Qt::CaseInsensitive));
#endif

        // Session-level override takes highest priority
        QCOMPARE(cfg.resolveSshBinary("/custom/session/ssh"), QString("/custom/session/ssh"));

        // Custom path configured in AppConfig
        cfg.sshBinaryMode = "Custom";
        cfg.customSshPath = "/usr/local/bin/custom-ssh";
        QCOMPARE(cfg.resolveSshBinary(), QString("/usr/local/bin/custom-ssh"));

        // Session-level override still beats custom app config
        QCOMPARE(cfg.resolveSshBinary("/session/specific/ssh"), QString("/session/specific/ssh"));
    }

    void testTerminalFontConfig() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString testConfigPath = tempDir.path() + "/app_config.json";

        AppConfig cfg;
        cfg.font.terminalFontFamily = "JetBrainsMono Nerd Font";
        cfg.font.terminalFontSize = 13;
        QVERIFY(cfg.save(testConfigPath));

        AppConfig loaded;
        QVERIFY(loaded.load(testConfigPath));
        QCOMPARE(loaded.font.terminalFontFamily, QString("JetBrainsMono Nerd Font"));
        QCOMPARE(loaded.font.terminalFontSize, 13);
    }

    void testPortablePathDiscovery() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString pDir = tempDir.path();

        qputenv("NICETERM_PORTABLE_DIR", pDir.toUtf8());
        QVERIFY(AppConfig::isPortableMode());
        QCOMPARE(AppConfig::portableDirectory(), QDir::cleanPath(pDir));
        QCOMPARE(AppConfig::defaultDirectory(), QDir::cleanPath(pDir));
        QCOMPARE(AppConfig::defaultAppConfigPath(), QDir::cleanPath(pDir) + "/app_config.json");
        QCOMPARE(AppConfig::defaultSessionsPath(), QDir::cleanPath(pDir) + "/sessions.json");

        // Relative paths inside portable app_config.json resolve relative to app_config.json dir
        AppConfig cfg;
        cfg.sessionConfigPath = "usb_sessions.json";
        cfg.logging.defaultLogDirectory = "usb_logs";
        QVERIFY(cfg.save(AppConfig::defaultAppConfigPath()));

        AppConfig loaded;
        QVERIFY(loaded.load(AppConfig::defaultAppConfigPath()));
        QCOMPARE(loaded.sessionConfigPath, QDir::cleanPath(pDir) + "/usb_sessions.json");
        QCOMPARE(loaded.logging.defaultLogDirectory, QDir::cleanPath(pDir) + "/usb_logs");

        qunsetenv("NICETERM_PORTABLE_DIR");

        // AppImage portable detection via APPIMAGE env var
        QFile marker(pDir + "/sessions.json");
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        qputenv("APPIMAGE", (pDir + "/NiceTerm-x86_64.AppImage").toUtf8());
        QVERIFY(AppConfig::isPortableMode());
        QCOMPARE(AppConfig::portableDirectory(), QDir::cleanPath(pDir));
        qunsetenv("APPIMAGE");
    }
};

QTEST_MAIN(TestAppConfig)
#include "test_app_config.moc"

