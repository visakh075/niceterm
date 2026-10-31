#include <QCoreApplication>
#include <QTest>
#include <QTemporaryDir>
#include "../src/core/SessionConfig.h"
#include "../src/core/ConfigManager.h"

using namespace NiceTerm;

class TestConfig : public QObject {
    Q_OBJECT
private slots:
    void testSessionSerialization() {
        SessionConfig cfg;
        cfg.id = "test-uuid-123";
        cfg.name = "Prod Switch 01";
        cfg.folder = "Datacenter/Network";
        cfg.protocol = "SSH";
        cfg.host = "10.20.30.40";
        cfg.port = 2222;
        cfg.username = "netadmin";
        cfg.authType = "password";
        cfg.password = "P@ssword123!";
        cfg.initialCommand = "/bin/zsh";
        cfg.keyPath = "/home/user/.ssh/id_ed25519";
        cfg.colorScheme = "TeraTerm Green";
        cfg.autoLog = true;
        cfg.logMode = "Timestamped";
        cfg.proxyType = "ProxyCommand";
        cfg.proxyCommand = "ssh -W %h:%p bastion.corp.net";
        cfg.proxyJump = "jump.corp.net:22";
        cfg.forwardAgent = true;
        cfg.compression = true;
        cfg.localForward = "8080:localhost:80";
        cfg.remoteForward = "9000:localhost:9000";
        cfg.dynamicForward = "1080";
        cfg.extraOptions = QStringList{"StrictHostKeyChecking=accept-new", "ServerAliveInterval=30"};

        QJsonObject json = cfg.toJson();
        SessionConfig restored = SessionConfig::fromJson(json);

        QCOMPARE(restored.id, cfg.id);
        QCOMPARE(restored.name, cfg.name);
        QCOMPARE(restored.folder, cfg.folder);
        QCOMPARE(restored.protocol, cfg.protocol);
        QCOMPARE(restored.host, cfg.host);
        QCOMPARE(restored.port, 2222);
        QCOMPARE(restored.username, QString("netadmin"));
        QCOMPARE(restored.authType, QString("password"));
        QCOMPARE(restored.password, QString("P@ssword123!"));
        QCOMPARE(restored.initialCommand, QString("/bin/zsh"));
        QCOMPARE(restored.keyPath, cfg.keyPath);
        QCOMPARE(restored.colorScheme, QString("TeraTerm Green"));
        QCOMPARE(restored.autoLog, true);
        QCOMPARE(restored.logMode, QString("Timestamped"));
        QCOMPARE(restored.proxyType, QString("ProxyCommand"));
        QCOMPARE(restored.proxyCommand, QString("ssh -W %h:%p bastion.corp.net"));
        QCOMPARE(restored.proxyJump, QString("jump.corp.net:22"));
        QCOMPARE(restored.forwardAgent, true);
        QCOMPARE(restored.compression, true);
        QCOMPARE(restored.localForward, QString("8080:localhost:80"));
        QCOMPARE(restored.remoteForward, QString("9000:localhost:9000"));
        QCOMPARE(restored.dynamicForward, QString("1080"));
        QCOMPARE(restored.extraOptions.size(), 2);
        QCOMPARE(restored.extraOptions[0], QString("StrictHostKeyChecking=accept-new"));
    }

    void testConfigManagerPersistence() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/sessions.json";

        ConfigManager cm;
        QVERIFY(cm.load(filePath)); // Creates default samples

        // Add custom folder and session
        cm.addFolder("Staging");
        QVERIFY(cm.folders().contains("Staging"));

        SessionConfig custom;
        custom.id = "staging-01";
        custom.name = "Staging Web 01";
        custom.folder = "Staging";
        custom.host = "192.168.1.50";
        cm.addSession(custom);

        QVERIFY(cm.hasSession("staging-01"));
        QCOMPARE(cm.sessionsInFolder("Staging").size(), 1);

        // Reload from disk into a fresh instance
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QVERIFY(cm2.hasSession("staging-01"));
        QCOMPARE(cm2.getSession("staging-01").name, QString("Staging Web 01"));
        QVERIFY(cm2.folders().contains("Staging"));

        // Remove session
        cm2.removeSession("staging-01");
        QVERIFY(!cm2.hasSession("staging-01"));
    }

    void testAddOrUpdateSessionWithPasswordPreservation() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/sessions.json";

        ConfigManager cm;
        QVERIFY(cm.load(filePath));

        // Initial session with saved password
        SessionConfig s1;
        s1.id = "db-prod";
        s1.name = "prod-db";
        s1.folder = "Databases";
        s1.host = "10.0.0.1";
        s1.password = "InitialPassword123!";
        s1.authType = "password";
        cm.addSession(s1);

        QCOMPARE(cm.getSession("db-prod").password, QString("InitialPassword123!"));

        // Re-imported session from SSH config with same name & folder, but new IP and NO password
        SessionConfig imported;
        imported.id = "new-uuid-999";
        imported.name = "prod-db";
        imported.folder = "Databases";
        imported.host = "10.0.0.50";
        imported.password = ""; // SSH configs don't contain passwords
        imported.authType = "interactive";

        cm.addOrUpdateSession(imported);

        // Verify session was updated, not duplicated
        auto sessions = cm.sessionsInFolder("Databases");
        QCOMPARE(sessions.size(), 1);
        QCOMPARE(sessions[0].host, QString("10.0.0.50"));
        // Saved password must be preserved!
        QCOMPARE(sessions[0].password, QString("InitialPassword123!"));
        QCOMPARE(sessions[0].authType, QString("password"));

        // Verify persisted to disk
        ConfigManager cmReload;
        QVERIFY(cmReload.load(filePath));
        auto reloaded = cmReload.sessionsInFolder("Databases");
        QCOMPARE(reloaded.size(), 1);
        QCOMPARE(reloaded[0].host, QString("10.0.0.50"));
        QCOMPARE(reloaded[0].password, QString("InitialPassword123!"));
    }
};

QTEST_MAIN(TestConfig)
#include "test_config.moc"

