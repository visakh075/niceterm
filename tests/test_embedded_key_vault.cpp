#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QFileInfo>
#include "../src/core/CryptoHelper.h"
#include "../src/core/EmbeddedKeyConfig.h"
#include "../src/core/EmbeddedKeyMaterializer.h"
#include "../src/core/ProxyJumpResolver.h"
#include "../src/core/ConfigManager.h"
#include "../src/core/SessionConfig.h"

using namespace NiceTerm;

class TestEmbeddedKeyVault : public QObject {
    Q_OBJECT
private slots:
    void testScryptVaultEncryptionAndScrub();
    void testEncryptedOnlyPersistence();
    void testMaterializerPermissionsAndCleanup();
    void testSessionConfigEmbeddedKeyId();
    void testProxyJumpUsesNiceTermConfigFirst();
};

void TestEmbeddedKeyVault::testScryptVaultEncryptionAndScrub() {
    const QByteArray sampleKey = "-----BEGIN OPENSSH PRIVATE KEY-----\nTESTKEYDATA\n-----END OPENSSH PRIVATE KEY-----\n";
    const QString pass = "StrongPortablePassphrase!2026";

    QString cipher = CryptoHelper::encryptVaultSecret(sampleKey, pass);
    QVERIFY(cipher.startsWith("enc:scrypt:"));

    bool ok = false;
    QByteArray wrong = CryptoHelper::decryptVaultSecret(cipher, "WrongPass", &ok);
    QVERIFY(!ok);
    QVERIFY(wrong.isEmpty());

    QByteArray plain = CryptoHelper::decryptVaultSecret(cipher, pass, &ok);
    QVERIFY(ok);
    QCOMPARE(plain, sampleKey);

    CryptoHelper::secureZero(plain);
    QVERIFY(plain.isEmpty());
}

void TestEmbeddedKeyVault::testEncryptedOnlyPersistence() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString plainPath = dir.filePath("sessions_plain.json");
    const QString encPath = dir.filePath("sessions_enc.json");
    const QString pass = "VaultMasterPass!99";
    const QString pem = "-----BEGIN OPENSSH PRIVATE KEY-----\nSECRET_PORTABLE_KEY\n-----END OPENSSH PRIVATE KEY-----\n";

    ConfigManager mgr;
    QVERIFY(mgr.createNewSessionFile(plainPath, QString()));

    EmbeddedKeyConfig k;
    k.name = "Portable Ed25519";
    k.keyType = EmbeddedKeyConfig::detectKeyType(pem);
    k.encryptedPrivateKey = CryptoHelper::encryptVaultSecret(pem.toUtf8(), pass);
    mgr.addOrUpdateEmbeddedKey(k);

    // Unencrypted save must NOT write keys
    QFile plainFile(plainPath);
    QVERIFY(plainFile.open(QIODevice::ReadOnly));
    QByteArray plainContent = plainFile.readAll();
    plainFile.close();
    QVERIFY(!plainContent.contains("SECRET_PORTABLE_KEY"));
    QVERIFY(!plainContent.contains("\"keys\""));

    // Encrypted save MUST persist keys
    QVERIFY(mgr.save(encPath, pass));
    QFile encFile(encPath);
    QVERIFY(encFile.open(QIODevice::ReadOnly));
    QByteArray rawEnc = encFile.readAll();
    encFile.close();
    QVERIFY(CryptoHelper::isEncryptedFileContent(rawEnc));
    QVERIFY(!rawEnc.contains("SECRET_PORTABLE_KEY"));

    ConfigManager mgr2;
    QVERIFY(mgr2.load(encPath, pass));
    QCOMPARE(mgr2.embeddedKeys().size(), 1);
    EmbeddedKeyConfig loaded = mgr2.getEmbeddedKey(k.id);
    QCOMPARE(loaded.name, QString("Portable Ed25519"));
    QCOMPARE(loaded.keyType, QString("OpenSSH"));
    QVERIFY(loaded.isDoubleEncrypted());
}

void TestEmbeddedKeyVault::testMaterializerPermissionsAndCleanup() {
    const QString pem = "-----BEGIN OPENSSH PRIVATE KEY-----\nMATERIALIZED_KEY\n-----END OPENSSH PRIVATE KEY-----";
    const QString pass = "MaterializePass!1";

    EmbeddedKeyConfig k;
    k.name = "Test Key";
    k.encryptedPrivateKey = CryptoHelper::encryptVaultSecret(pem.toUtf8(), pass);

    QString createdPath;
    {
        EmbeddedKeyMaterializer mat;
        QString err;
        QVERIFY(mat.materialize(k, pass, &err));
        createdPath = mat.tempKeyPath();
        QVERIFY(!createdPath.isEmpty());
        QVERIFY(QFile::exists(createdPath));

        QFileInfo info(createdPath);
        QFile::Permissions perms = info.permissions();
        QVERIFY(perms & QFileDevice::ReadOwner);
        QVERIFY(perms & QFileDevice::WriteOwner);
        QVERIFY(!(perms & QFileDevice::ReadGroup));
        QVERIFY(!(perms & QFileDevice::ReadOther));

        QFile f(createdPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(f.readAll()), pem + "\n");
    }

    // Must be wiped and removed on destruction
    QVERIFY(!QFile::exists(createdPath));
}

void TestEmbeddedKeyVault::testSessionConfigEmbeddedKeyId() {
    SessionConfig cfg;
    cfg.name = "Prod";
    cfg.protocol = "SSH";
    cfg.host = "prod.example.com";
    cfg.authType = "key";
    cfg.embeddedKeyId = "key-uuid-123";

    QJsonObject json = cfg.toJson(false);
    SessionConfig restored = SessionConfig::fromJson(json);
    QCOMPARE(restored.embeddedKeyId, QString("key-uuid-123"));
}

void TestEmbeddedKeyVault::testProxyJumpUsesNiceTermConfigFirst() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString encPath = dir.filePath("pj_sessions_enc.json");
    const QString pass = "JumpVaultPass!2026";
    const QString pem = "-----BEGIN OPENSSH PRIVATE KEY-----\nJUMP_KEY_DATA\n-----END OPENSSH PRIVATE KEY-----\n";

    ConfigManager& mgr = ConfigManager::instance();
    QVERIFY(mgr.createNewSessionFile(encPath, pass));

    EmbeddedKeyConfig jumpKey;
    jumpKey.name = "delldeb_key";
    jumpKey.encryptedPrivateKey = CryptoHelper::encryptVaultSecret(pem.toUtf8(), pass);
    mgr.addOrUpdateEmbeddedKey(jumpKey);

    SessionConfig jumpSession;
    jumpSession.name = "delldeb_cloud";
    jumpSession.protocol = "SSH";
    jumpSession.host = "delldeb.visakh075.com";
    jumpSession.port = 2222;
    jumpSession.username = "hermit";
    jumpSession.authType = "key";
    jumpSession.embeddedKeyId = jumpKey.id;

    SessionConfig targetSession;
    targetSession.name = "openwrt_cloud";
    targetSession.protocol = "SSH";
    targetSession.host = "192.169.0.1";
    targetSession.port = 22;
    targetSession.username = "root";
    targetSession.proxyType = "ProxyJump";
    targetSession.proxyJump = "delldeb_cloud";

    QString cfgPath;
    {
        ProxyJumpResolver resolver;
        QString err;
        QVERIFY(resolver.resolve(targetSession, {jumpSession, targetSession}, pass, &err));
        QCOMPARE(resolver.resolvedJumpArg(), QString("delldeb_cloud"));
        QVERIFY(resolver.hasTempConfig());
        cfgPath = resolver.tempConfigPath();
        QVERIFY(QFile::exists(cfgPath));

        QFile f(cfgPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString cfgText = QString::fromUtf8(f.readAll());
        QVERIFY(cfgText.contains("Host delldeb_cloud"));
        QVERIFY(cfgText.contains("HostName delldeb.visakh075.com"));
        QVERIFY(cfgText.contains("Port 2222"));
        QVERIFY(cfgText.contains("User hermit"));
        QVERIFY(cfgText.contains("IdentitiesOnly yes"));
        // NiceTerm Host block must appear BEFORE Include ~/.ssh/config so NiceTerm wins
        int hostIdx = cfgText.indexOf("Host delldeb_cloud");
        int incIdx = cfgText.indexOf("Include ~/.ssh/config");
        QVERIFY(hostIdx >= 0 && incIdx > hostIdx);
    }

    // Temp config must be removed on destruction
    QVERIFY(!QFile::exists(cfgPath));
}

QTEST_MAIN(TestEmbeddedKeyVault)
#include "test_embedded_key_vault.moc"
