#ifndef NICETERM_CRYPTOHELPER_H
#define NICETERM_CRYPTOHELPER_H

#include <QString>
#include <QByteArray>
#include <QJsonObject>

namespace NiceTerm {

struct EncryptedPayload {
    bool valid = false;
    QString kdf = "PBKDF2-SHA256";
    int iterations = 100000;
    QByteArray salt;
    QByteArray iv;
    QByteArray tag;
    QByteArray ciphertext;

    QJsonObject toJson() const;
    static EncryptedPayload fromJson(const QJsonObject& obj);
};

class CryptoHelper {
public:
    // Core AES-256-GCM encryption & decryption
    static QString encrypt(const QByteArray& plainData, const QString& customKey = QString());
    static QByteArray decrypt(const QString& encodedCipher, const QString& customKey = QString());

    // Memory-hard scrypt + AES-256-GCM encryption for Key Vault secrets (requires explicit passphrase)
    static QString encryptVaultSecret(const QByteArray& plainData, const QString& passphrase);
    static QByteArray decryptVaultSecret(const QString& encodedCipher, const QString& passphrase, bool* ok = nullptr);

    // Securely scrub sensitive buffers from memory using OPENSSL_cleanse
    static void secureZero(QByteArray& buf);
    static void secureZero(QString& str);

    // Convenient String helpers
    static QString encryptString(const QString& plainText, const QString& customKey = QString());
    static QString decryptString(const QString& cipherText, const QString& customKey = QString());

    // Whole-payload / File encryption & decryption with explicit passphrase
    static EncryptedPayload encryptPayload(const QByteArray& plainData, const QString& passphrase);
    static QByteArray decryptPayload(const EncryptedPayload& payload, const QString& passphrase, bool* ok = nullptr);
    static bool isEncryptedFileContent(const QByteArray& fileData);

    // Detection
    static bool isEncrypted(const QString& str);

    // Master Password management
    static void setMasterPassword(const QString& password);
    static QString masterPassword();
    static bool hasMasterPassword();
    static void clearMasterPassword();

    // Machine-bound fallback entropy
    static QByteArray defaultMachineKey();

private:
    static QByteArray deriveKey(const QString& passphrase, const QByteArray& salt,
                                const QString& kdf = "PBKDF2-SHA256", int iterations = 100000,
                                bool allowMachineFallback = true);
    static QString s_masterPassword;
};

} // namespace NiceTerm

#endif // NICETERM_CRYPTOHELPER_H
