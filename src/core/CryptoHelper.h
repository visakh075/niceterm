#ifndef NICETERM_CRYPTOHELPER_H
#define NICETERM_CRYPTOHELPER_H

#include <QString>
#include <QByteArray>

namespace NiceTerm {

class CryptoHelper {
public:
    // Core AES-256-GCM encryption & decryption
    static QString encrypt(const QByteArray& plainData, const QString& customKey = QString());
    static QByteArray decrypt(const QString& encodedCipher, const QString& customKey = QString());

    // Convenient String helpers
    static QString encryptString(const QString& plainText, const QString& customKey = QString());
    static QString decryptString(const QString& cipherText, const QString& customKey = QString());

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
    static QByteArray deriveKey(const QString& passphrase, const QByteArray& salt);
    static QString s_masterPassword;
};

} // namespace NiceTerm

#endif // NICETERM_CRYPTOHELPER_H
