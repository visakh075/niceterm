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
        // Sensitive credentials must be encrypted in JSON serialization
        QVERIFY(json.contains("encrypted"));
        QVERIFY(json["encrypted"].toBool());
        QVERIFY(json.contains("encryptedData"));
        QVERIFY(!json.contains("password")); // Password must not be exposed in cleartext!
        QVERIFY(!json.contains("totpSecret"));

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

    void testAes256GcmCryptoHelper() {
        QString original = "SuperSecretPassword!@#123";
        QString encrypted = CryptoHelper::encryptString(original);
        QVERIFY(CryptoHelper::isEncrypted(encrypted));
        QVERIFY(!encrypted.contains(original));

        QString decrypted = CryptoHelper::decryptString(encrypted);
        QCOMPARE(decrypted, original);

        // Custom master key
        QString customPass = "MyStrongMasterKey2026!";
        QString encWithCustom = CryptoHelper::encryptString(original, customPass);
        QVERIFY(CryptoHelper::isEncrypted(encWithCustom));
        QCOMPARE(CryptoHelper::decryptString(encWithCustom, customPass), original);

        // Decryption with wrong key must fail safely
        QString wrongDec = CryptoHelper::decryptString(encWithCustom, "WrongPassword");
        QVERIFY(wrongDec.isEmpty());

        // Tamper detection: modifying 1 character in ciphertext must fail GCM tag verification
        QString tampered = encWithCustom;
        int lastIdx = tampered.size() - 2;
        tampered[lastIdx] = (tampered[lastIdx] == 'A') ? 'B' : 'A';
        QVERIFY(CryptoHelper::decryptString(tampered, customPass).isEmpty());
    }

    void testDiskEncryptionProtection() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/sessions.json";

        ConfigManager cm;
        QVERIFY(cm.load(filePath));

        SessionConfig secCfg;
        secCfg.id = "sec-ssh-1";
        secCfg.name = "Vault Node";
        secCfg.protocol = "SSH";
        secCfg.host = "192.168.10.99";
        secCfg.username = "root";
        secCfg.password = "ClassifiedSecret987!";
        secCfg.totpSecret = "JBSWY3DPEHPK3PXP";
        cm.addSession(secCfg);

        // Read raw disk file
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray diskBytes = file.readAll();
        file.close();

        // Plaintext secrets MUST NOT appear anywhere on disk!
        QVERIFY(!diskBytes.contains("ClassifiedSecret987!"));
        QVERIFY(!diskBytes.contains("JBSWY3DPEHPK3PXP"));
        QVERIFY(diskBytes.contains("enc:v1:"));
        QVERIFY(diskBytes.contains("\"encrypted\": true"));

        // Reload via ConfigManager and verify all secrets are intact in memory
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QVERIFY(cm2.hasSession("sec-ssh-1"));
        SessionConfig loaded = cm2.getSession("sec-ssh-1");
        QCOMPARE(loaded.password, QString("ClassifiedSecret987!"));
        QCOMPARE(loaded.totpSecret, QString("JBSWY3DPEHPK3PXP"));
        QCOMPARE(loaded.host, QString("192.168.10.99"));
    }

    void testLegacyCleartextConfigMigration() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/legacy_sessions.json";

        // Manually write legacy cleartext v1 sessions.json
        QJsonObject legacySess;
        legacySess["id"] = "legacy-1";
        legacySess["name"] = "Old Server";
        legacySess["protocol"] = "SSH";
        legacySess["host"] = "legacy.corp.internal";
        legacySess["port"] = 22;
        legacySess["username"] = "admin";
        legacySess["password"] = "OldCleartextSecret456";

        QJsonArray sessArr;
        sessArr.append(legacySess);

        QJsonObject root;
        root["folders"] = QJsonArray();
        root["sessions"] = sessArr;

        QFile file(filePath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(root).toJson());
        file.close();

        // Load into ConfigManager
        ConfigManager cm;
        QVERIFY(cm.load(filePath));
        QVERIFY(cm.hasSession("legacy-1"));
        QCOMPARE(cm.getSession("legacy-1").password, QString("OldCleartextSecret456"));

        // Resave and verify migrated to encrypted storage
        QVERIFY(cm.save());

        QFile recheck(filePath);
        QVERIFY(recheck.open(QIODevice::ReadOnly));
        QByteArray updatedBytes = recheck.readAll();
        recheck.close();

        QVERIFY(!updatedBytes.contains("OldCleartextSecret456"));
        QVERIFY(updatedBytes.contains("enc:v1:"));
    }

    void testEncryptedPayloadRoundtrip() {
        QByteArray plainText = "{\"formatVersion\":3,\"sessions\":[{\"name\":\"Server1\",\"host\":\"192.168.1.10\"}]}";
        QString passphrase = "SuperSecureSessionPassword99!";

        EncryptedPayload payload = CryptoHelper::encryptPayload(plainText, passphrase);
        QVERIFY(payload.valid);
        QCOMPARE(payload.kdf, QString("PBKDF2-SHA256"));
        QCOMPARE(payload.iterations, 600000);
        QCOMPARE(payload.salt.size(), 16);
        QCOMPARE(payload.iv.size(), 12);
        QCOMPARE(payload.tag.size(), 16);
        QVERIFY(!payload.ciphertext.isEmpty());

        // Check JSON serialization
        QJsonObject json = payload.toJson();
        QVERIFY(json.value("encrypted").toBool());
        QCOMPARE(json.value("kdf").toString(), QString("PBKDF2-SHA256"));

        QJsonDocument doc(json);
        QByteArray jsonBytes = doc.toJson();
        QVERIFY(CryptoHelper::isEncryptedFileContent(jsonBytes));

        EncryptedPayload restoredPayload = EncryptedPayload::fromJson(json);
        QVERIFY(restoredPayload.valid);

        // Decrypt with correct passphrase
        bool ok = false;
        QByteArray decrypted = CryptoHelper::decryptPayload(restoredPayload, passphrase, &ok);
        QVERIFY(ok);
        QCOMPARE(decrypted, plainText);

        // Decrypt with wrong passphrase -> must fail
        bool failOk = true;
        QByteArray failed = CryptoHelper::decryptPayload(restoredPayload, "WrongPassword!", &failOk);
        QVERIFY(!failOk);
        QVERIFY(failed.isEmpty());
    }

    void testLockedSessionFilePortability() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/locked_sessions.json";
        QString masterPass = "FileKey_2026_Prod!";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, masterPass));
        QVERIFY(cm.isFileLocked());
        QCOMPARE(cm.filePassphrase(), masterPass);

        // Add a secret session
        SessionConfig s;
        s.id = "prod-core-1";
        s.name = "Core Switch";
        s.host = "10.100.1.1";
        s.password = "SwitchSecretPassword!";
        cm.addSession(s);

        // Verify disk file is encrypted with formatVersion 3
        QVERIFY(cm.isFileEncrypted(filePath));
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray diskData = file.readAll();
        file.close();

        QVERIFY(!diskData.contains("Core Switch"));
        QVERIFY(!diskData.contains("SwitchSecretPassword!"));
        QVERIFY(diskData.contains("\"kdf\": \"PBKDF2-SHA256\""));

        // New fresh ConfigManager instance simulating a different machine
        ConfigManager cm2;
        // Attempt load without passphrase -> fails
        QVERIFY(!cm2.load(filePath, ""));
        // Attempt load with wrong passphrase -> fails
        QVERIFY(!cm2.load(filePath, "BadPass"));
        // Load with correct passphrase -> succeeds
        QVERIFY(cm2.load(filePath, masterPass));
        QVERIFY(cm2.isFileLocked());
        QVERIFY(cm2.hasSession("prod-core-1"));
        QCOMPARE(cm2.getSession("prod-core-1").name, QString("Core Switch"));
        QCOMPARE(cm2.getSession("prod-core-1").password, QString("SwitchSecretPassword!"));
    }

    void testUnlockedSessionFile() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/plain_sessions.json";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, ""));
        QVERIFY(!cm.isFileLocked());
        QVERIFY(!cm.isFileEncrypted(filePath));

        SessionConfig s;
        s.id = "plain-web-1";
        s.name = "Public Mirror";
        s.host = "mirror.kernel.org";
        cm.addSession(s);

        // Read file on disk: should be plain JSON with encrypted: false
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray diskData = file.readAll();
        file.close();

        QVERIFY(diskData.contains("\"encrypted\": false"));
        QVERIFY(diskData.contains("Public Mirror"));

        // Load into fresh instance without passphrase
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QVERIFY(!cm2.isFileLocked());
        QVERIFY(cm2.hasSession("plain-web-1"));
        QCOMPARE(cm2.getSession("plain-web-1").host, QString("mirror.kernel.org"));
    }

    void testFolderManagement() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/folders_test.json";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, ""));

        // Clean additions
        cm.addFolder("Cloud");
        cm.addFolder("Cloud/AWS");
        cm.addFolder("Cloud/GCP");
        cm.addFolder("/LeadingSlash/"); // slashes should be cleaned

        QVERIFY(cm.folders().contains("Cloud"));
        QVERIFY(cm.folders().contains("Cloud/AWS"));
        QVERIFY(cm.folders().contains("Cloud/GCP"));
        QVERIFY(cm.folders().contains("LeadingSlash"));

        // Add sessions to folders
        SessionConfig s1; s1.id = "s1"; s1.name = "EC2"; s1.folder = "Cloud/AWS"; cm.addSession(s1);
        SessionConfig s2; s2.id = "s2"; s2.name = "GCE"; s2.folder = "Cloud/GCP"; cm.addSession(s2);
        SessionConfig s3; s3.id = "s3"; s3.name = "General"; s3.folder = "Cloud"; cm.addSession(s3);

        QCOMPARE(cm.sessionsInFolder("Cloud/AWS").size(), 1);
        QCOMPARE(cm.sessionsInFolder("Cloud").size(), 1);

        // Delete parent folder "Cloud" -> subfolders and child sessions must be cleaned up
        cm.removeFolder("Cloud");
        QVERIFY(!cm.folders().contains("Cloud"));
        QVERIFY(!cm.folders().contains("Cloud/AWS"));
        QVERIFY(!cm.folders().contains("Cloud/GCP"));

        // Sessions should be moved to root
        QCOMPARE(cm.getSession("s1").folder, QString(""));
        QCOMPARE(cm.getSession("s2").folder, QString(""));
        QCOMPARE(cm.getSession("s3").folder, QString(""));

        // Reload from disk
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QVERIFY(!cm2.folders().contains("Cloud"));
        QCOMPARE(cm2.getSession("s1").folder, QString(""));
    }

    void testRenameAndMoveSession() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/rename_move.json";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, ""));

        SessionConfig s;
        s.id = "router-01";
        s.name = "Core Router";
        s.folder = "";
        cm.addSession(s);

        // Rename
        QVERIFY(cm.renameSession("router-01", "Core Gateway"));
        QCOMPARE(cm.getSession("router-01").name, QString("Core Gateway"));
        // Empty rename rejected
        QVERIFY(!cm.renameSession("router-01", "  "));

        // Move to folder
        QVERIFY(cm.moveSession("router-01", "Network"));
        QCOMPARE(cm.getSession("router-01").folder, QString("Network"));
        QVERIFY(cm.folders().contains("Network"));

        // Move to subfolder
        QVERIFY(cm.moveSession("router-01", "Network/Routers"));
        QCOMPARE(cm.getSession("router-01").folder, QString("Network/Routers"));

        // Move back to root
        QVERIFY(cm.moveSession("router-01", ""));
        QCOMPARE(cm.getSession("router-01").folder, QString(""));

        // Persistence
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QCOMPARE(cm2.getSession("router-01").name, QString("Core Gateway"));
        QCOMPARE(cm2.getSession("router-01").folder, QString(""));
    }

    void testRenameFolderCascadingAndCycles() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/rename_folder.json";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, ""));

        cm.addFolder("Infra");
        cm.addFolder("Infra/Net");
        cm.addFolder("Infra/Net/Switches");

        SessionConfig s1; s1.id = "s1"; s1.name = "Switch 1"; s1.folder = "Infra/Net/Switches"; cm.addSession(s1);
        SessionConfig s2; s2.id = "s2"; s2.name = "Firewall"; s2.folder = "Infra/Net"; cm.addSession(s2);
        SessionConfig s3; s3.id = "s3"; s3.name = "Host"; s3.folder = "Infra"; cm.addSession(s3);

        // Cycle check: cannot rename/move Infra to Infra/Net/Child
        QVERIFY(!cm.renameFolder("Infra", "Infra/Net/Child"));

        // Rename Infra/Net -> Infra/Networking
        QVERIFY(cm.renameFolder("Infra/Net", "Infra/Networking"));

        QVERIFY(cm.folders().contains("Infra/Networking"));
        QVERIFY(cm.folders().contains("Infra/Networking/Switches"));
        QVERIFY(!cm.folders().contains("Infra/Net"));
        QVERIFY(!cm.folders().contains("Infra/Net/Switches"));

        // Verify sessions updated
        QCOMPARE(cm.getSession("s1").folder, QString("Infra/Networking/Switches"));
        QCOMPARE(cm.getSession("s2").folder, QString("Infra/Networking"));
        QCOMPARE(cm.getSession("s3").folder, QString("Infra"));

        // Rename top-level Infra -> Hardware
        QVERIFY(cm.renameFolder("Infra", "Hardware"));
        QVERIFY(cm.folders().contains("Hardware"));
        QVERIFY(cm.folders().contains("Hardware/Networking"));
        QVERIFY(cm.folders().contains("Hardware/Networking/Switches"));

        QCOMPARE(cm.getSession("s1").folder, QString("Hardware/Networking/Switches"));
        QCOMPARE(cm.getSession("s2").folder, QString("Hardware/Networking"));
        QCOMPARE(cm.getSession("s3").folder, QString("Hardware"));

        // Persistence
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));
        QVERIFY(cm2.folders().contains("Hardware/Networking/Switches"));
        QCOMPARE(cm2.getSession("s1").folder, QString("Hardware/Networking/Switches"));
    }

    void testSessionAndFolderReorderingPersistence() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString filePath = tempDir.path() + "/reorder.json";

        ConfigManager cm;
        QVERIFY(cm.createNewSessionFile(filePath, ""));

        // Clear default samples by removing them
        for (const auto& s : cm.sessions()) cm.removeSession(s.id);
        for (const auto& f : cm.folders()) cm.removeFolder(f);

        cm.addFolder("Alpha");
        cm.addFolder("Alpha/Sub1");
        cm.addFolder("Alpha/Sub2");
        cm.addFolder("Beta");
        cm.addFolder("Gamma");

        SessionConfig a1; a1.id = "a1"; a1.name = "A1"; a1.folder = "Alpha"; cm.addSession(a1);
        SessionConfig a2; a2.id = "a2"; a2.name = "A2"; a2.folder = "Alpha"; cm.addSession(a2);
        SessionConfig a3; a3.id = "a3"; a3.name = "A3"; a3.folder = "Alpha"; cm.addSession(a3);
        SessionConfig b1; b1.id = "b1"; b1.name = "B1"; b1.folder = "Beta"; cm.addSession(b1);

        // 1. Step move session up/down within Alpha
        QVERIFY(!cm.moveSessionStep("a1", -1)); // already at top
        QVERIFY(!cm.moveSessionStep("a3", 1));  // already at bottom
        QVERIFY(cm.moveSessionStep("a3", -1)); // Alpha: a1, a3, a2
        QVERIFY(cm.moveSessionStep("a1", 1));  // Alpha: a3, a1, a2

        auto alphaSessions = cm.sessionsInFolder("Alpha");
        QCOMPARE(alphaSessions.size(), 3);
        QCOMPARE(alphaSessions[0].id, QString("a3"));
        QCOMPARE(alphaSessions[1].id, QString("a1"));
        QCOMPARE(alphaSessions[2].id, QString("a2"));

        // 2. Move b1 into Alpha before a1
        QVERIFY(cm.moveSessionTo("b1", "Alpha", "a1", true));
        alphaSessions = cm.sessionsInFolder("Alpha");
        QCOMPARE(alphaSessions.size(), 4);
        QCOMPARE(alphaSessions[0].id, QString("a3"));
        QCOMPARE(alphaSessions[1].id, QString("b1"));
        QCOMPARE(alphaSessions[2].id, QString("a1"));
        QCOMPARE(alphaSessions[3].id, QString("a2"));

        // 3. Step move folders at root and subfolder level
        QVERIFY(!cm.moveFolderStep("Alpha", -1)); // already first
        QVERIFY(cm.moveFolderStep("Alpha", 1));   // Beta, Alpha (with Sub1, Sub2), Gamma
        QCOMPARE(cm.siblingFolders("Alpha"), QStringList({"Beta", "Alpha", "Gamma"}));

        QVERIFY(cm.moveFolderStep("Alpha/Sub2", -1)); // Alpha/Sub2 before Alpha/Sub1
        QCOMPARE(cm.siblingFolders("Alpha/Sub2"), QStringList({"Alpha/Sub2", "Alpha/Sub1"}));

        // 4. Move Gamma into Alpha before Alpha/Sub2
        QVERIFY(cm.moveFolderTo("Gamma", "Alpha", "Alpha/Sub2", true));
        QCOMPARE(cm.siblingFolders("Alpha/Gamma"), QStringList({"Alpha/Gamma", "Alpha/Sub2", "Alpha/Sub1"}));

        // 5. Verify full persistence across reload
        ConfigManager cm2;
        QVERIFY(cm2.load(filePath));

        auto reloadedAlpha = cm2.sessionsInFolder("Alpha");
        QCOMPARE(reloadedAlpha.size(), 4);
        QCOMPARE(reloadedAlpha[0].id, QString("a3"));
        QCOMPARE(reloadedAlpha[1].id, QString("b1"));
        QCOMPARE(reloadedAlpha[2].id, QString("a1"));
        QCOMPARE(reloadedAlpha[3].id, QString("a2"));

        QCOMPARE(cm2.siblingFolders("Alpha"), QStringList({"Beta", "Alpha"}));
        QCOMPARE(cm2.siblingFolders("Alpha/Gamma"), QStringList({"Alpha/Gamma", "Alpha/Sub2", "Alpha/Sub1"}));
    }
};

QTEST_MAIN(TestConfig)
#include "test_config.moc"

