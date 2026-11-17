#include "CryptoHelper.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <QFile>
#include <QSysInfo>
#include <QHostInfo>
#include <QDir>
#include <QStringList>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

namespace NiceTerm {

QJsonObject EncryptedPayload::toJson() const {
    QJsonObject obj;
    obj["formatVersion"] = 3;
    obj["encrypted"] = true;
    obj["kdf"] = kdf;
    obj["iterations"] = iterations;
    obj["salt"] = QString::fromLatin1(salt.toBase64());
    obj["iv"] = QString::fromLatin1(iv.toBase64());
    obj["tag"] = QString::fromLatin1(tag.toBase64());
    obj["ciphertext"] = QString::fromLatin1(ciphertext.toBase64());
    return obj;
}

EncryptedPayload EncryptedPayload::fromJson(const QJsonObject& obj) {
    EncryptedPayload p;
    if (!obj.value("encrypted").toBool() || !obj.contains("ciphertext")) {
        return p;
    }
    p.kdf = obj.value("kdf").toString("PBKDF2-SHA256");
    p.iterations = obj.value("iterations").toInt(100000);
    p.salt = QByteArray::fromBase64(obj.value("salt").toString().toLatin1());
    p.iv = QByteArray::fromBase64(obj.value("iv").toString().toLatin1());
    p.tag = QByteArray::fromBase64(obj.value("tag").toString().toLatin1());
    p.ciphertext = QByteArray::fromBase64(obj.value("ciphertext").toString().toLatin1());
    p.valid = (p.salt.size() == 16 && p.iv.size() == 12 && p.tag.size() == 16 && !p.ciphertext.isEmpty());
    return p;
}

QString CryptoHelper::s_masterPassword = QString();

void CryptoHelper::setMasterPassword(const QString& password) {
    s_masterPassword = password;
}

QString CryptoHelper::masterPassword() {
    if (!s_masterPassword.isEmpty()) {
        return s_masterPassword;
    }
    return qEnvironmentVariable("NICETERM_FILE_PASSPHRASE");
}

bool CryptoHelper::hasMasterPassword() {
    return !s_masterPassword.isEmpty() || !qEnvironmentVariable("NICETERM_FILE_PASSPHRASE").isEmpty();
}

void CryptoHelper::clearMasterPassword() {
    s_masterPassword.clear();
}

QByteArray CryptoHelper::defaultMachineKey() {
    QByteArray rawId;

    // 1. Try Linux system machine-id
    const char* paths[] = {"/etc/machine-id", "/var/lib/dbus/machine-id"};
    for (const char* path : paths) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            rawId = file.readAll().trimmed();
            file.close();
            if (!rawId.isEmpty()) break;
        }
    }

    // 2. Fallback to system info & user profile
    if (rawId.isEmpty()) {
        rawId = QSysInfo::machineUniqueId();
    }
    if (rawId.isEmpty()) {
        rawId = QSysInfo::bootUniqueId();
    }

    QByteArray entropy = rawId + ":" + 
                         QHostInfo::localHostName().toUtf8() + ":" + 
                         QDir::homePath().toUtf8() + ":NiceTerm-MachineVault-Salt-v1";

    return QCryptographicHash::hash(entropy, QCryptographicHash::Sha256);
}

QByteArray CryptoHelper::deriveKey(const QString& passphrase, const QByteArray& salt) {
    QByteArray secret;
    if (!passphrase.isEmpty()) {
        secret = passphrase.toUtf8();
    } else if (hasMasterPassword()) {
        secret = s_masterPassword.toUtf8();
    } else {
        secret = defaultMachineKey();
    }

    QByteArray derivedKey(32, 0);
    const int iterations = 100000;

    int ret = PKCS5_PBKDF2_HMAC(
        secret.constData(),
        secret.size(),
        reinterpret_cast<const unsigned char*>(salt.constData()),
        salt.size(),
        iterations,
        EVP_sha256(),
        derivedKey.size(),
        reinterpret_cast<unsigned char*>(derivedKey.data())
    );

    if (ret != 1) {
        qWarning() << "CryptoHelper: Key derivation failed!";
        return QByteArray();
    }
    return derivedKey;
}

bool CryptoHelper::isEncrypted(const QString& str) {
    if (!str.startsWith("enc:v1:")) {
        return false;
    }
    QStringList parts = str.split(':');
    return (parts.size() == 6);
}

QString CryptoHelper::encrypt(const QByteArray& plainData, const QString& customKey) {
    const int SALT_LEN = 16;
    const int IV_LEN = 12;
    const int TAG_LEN = 16;

    unsigned char salt[SALT_LEN];
    if (RAND_bytes(salt, SALT_LEN) != 1) {
        return QString();
    }

    unsigned char iv[IV_LEN];
    if (RAND_bytes(iv, IV_LEN) != 1) {
        return QString();
    }

    QByteArray saltBytes(reinterpret_cast<const char*>(salt), SALT_LEN);
    QByteArray key = deriveKey(customKey, saltBytes);
    if (key.isEmpty()) {
        return QString();
    }

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        return QString();
    }

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_LEN, nullptr) != 1 ||
        EVP_EncryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char*>(key.constData()), iv) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QString();
    }

    QByteArray ciphertext;
    ciphertext.resize(plainData.size() + 16);
    int outlen = 0;
    if (EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()), &outlen,
                          reinterpret_cast<const unsigned char*>(plainData.constData()), plainData.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QString();
    }
    int totalLen = outlen;

    int tmplen = 0;
    if (EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()) + outlen, &tmplen) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QString();
    }
    totalLen += tmplen;
    ciphertext.resize(totalLen);

    unsigned char tag[TAG_LEN];
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, TAG_LEN, tag) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QString();
    }
    EVP_CIPHER_CTX_free(ctx);

    QString saltB64 = saltBytes.toBase64();
    QString ivB64 = QByteArray(reinterpret_cast<const char*>(iv), IV_LEN).toBase64();
    QString tagB64 = QByteArray(reinterpret_cast<const char*>(tag), TAG_LEN).toBase64();
    QString cipherB64 = ciphertext.toBase64();

    return QString("enc:v1:%1:%2:%3:%4").arg(saltB64, ivB64, tagB64, cipherB64);
}

QByteArray CryptoHelper::decrypt(const QString& encodedCipher, const QString& customKey) {
    if (!isEncrypted(encodedCipher)) {
        return encodedCipher.toUtf8();
    }

    QStringList parts = encodedCipher.split(':');
    if (parts.size() != 6) {
        return QByteArray();
    }

    QByteArray salt = QByteArray::fromBase64(parts[2].toUtf8());
    QByteArray iv = QByteArray::fromBase64(parts[3].toUtf8());
    QByteArray tag = QByteArray::fromBase64(parts[4].toUtf8());
    QByteArray ciphertext = QByteArray::fromBase64(parts[5].toUtf8());

    if (salt.size() != 16 || iv.size() != 12 || tag.size() != 16) {
        return QByteArray();
    }

    QByteArray key = deriveKey(customKey, salt);
    if (key.isEmpty()) {
        return QByteArray();
    }

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        return QByteArray();
    }

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, iv.size(), nullptr) != 1 ||
        EVP_DecryptInit_ex(ctx, nullptr, nullptr,
                           reinterpret_cast<const unsigned char*>(key.constData()),
                           reinterpret_cast<const unsigned char*>(iv.constData())) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }

    QByteArray plaintext;
    plaintext.resize(ciphertext.size());
    int outlen = 0;
    if (EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(plaintext.data()), &outlen,
                          reinterpret_cast<const unsigned char*>(ciphertext.constData()), ciphertext.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }
    int totalLen = outlen;

    // Set expected authentication tag before EVP_DecryptFinal
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, tag.size(),
                            const_cast<void*>(reinterpret_cast<const void*>(tag.constData()))) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }

    int tmplen = 0;
    int ret = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(plaintext.data()) + outlen, &tmplen);
    EVP_CIPHER_CTX_free(ctx);

    if (ret <= 0) {
        // Tag mismatch or corrupted payload
        return QByteArray();
    }
    totalLen += tmplen;
    plaintext.resize(totalLen);
    return plaintext;
}

QString CryptoHelper::encryptString(const QString& plainText, const QString& customKey) {
    if (plainText.isEmpty()) {
        return QString();
    }
    return encrypt(plainText.toUtf8(), customKey);
}

QString CryptoHelper::decryptString(const QString& cipherText, const QString& customKey) {
    if (!isEncrypted(cipherText)) {
        return cipherText;
    }
    QByteArray plain = decrypt(cipherText, customKey);
    return QString::fromUtf8(plain);
}

EncryptedPayload CryptoHelper::encryptPayload(const QByteArray& plainData, const QString& passphrase) {
    EncryptedPayload result;
    if (plainData.isEmpty() || passphrase.isEmpty()) {
        return result;
    }

    const int SALT_LEN = 16;
    const int IV_LEN = 12;
    const int TAG_LEN = 16;

    unsigned char salt[SALT_LEN];
    if (RAND_bytes(salt, SALT_LEN) != 1) return result;

    unsigned char iv[IV_LEN];
    if (RAND_bytes(iv, IV_LEN) != 1) return result;

    QByteArray saltBytes(reinterpret_cast<const char*>(salt), SALT_LEN);
    QByteArray key = deriveKey(passphrase, saltBytes);
    if (key.isEmpty()) return result;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return result;

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_LEN, nullptr) != 1 ||
        EVP_EncryptInit_ex(ctx, nullptr, nullptr, reinterpret_cast<const unsigned char*>(key.constData()), iv) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return result;
    }

    QByteArray ciphertext;
    ciphertext.resize(plainData.size() + 16);
    int outlen = 0;
    if (EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()), &outlen,
                          reinterpret_cast<const unsigned char*>(plainData.constData()), plainData.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return result;
    }
    int totalLen = outlen;

    int tmplen = 0;
    if (EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()) + outlen, &tmplen) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return result;
    }
    totalLen += tmplen;
    ciphertext.resize(totalLen);

    unsigned char tag[TAG_LEN];
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, TAG_LEN, tag) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return result;
    }
    EVP_CIPHER_CTX_free(ctx);

    result.valid = true;
    result.kdf = "PBKDF2-SHA256";
    result.iterations = 100000;
    result.salt = saltBytes;
    result.iv = QByteArray(reinterpret_cast<const char*>(iv), IV_LEN);
    result.tag = QByteArray(reinterpret_cast<const char*>(tag), TAG_LEN);
    result.ciphertext = ciphertext;
    return result;
}

QByteArray CryptoHelper::decryptPayload(const EncryptedPayload& payload, const QString& passphrase, bool* ok) {
    if (ok) *ok = false;
    if (!payload.valid || passphrase.isEmpty()) {
        return QByteArray();
    }

    QByteArray key = deriveKey(passphrase, payload.salt);
    if (key.isEmpty()) return QByteArray();

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return QByteArray();

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, payload.iv.size(), nullptr) != 1 ||
        EVP_DecryptInit_ex(ctx, nullptr, nullptr,
                           reinterpret_cast<const unsigned char*>(key.constData()),
                           reinterpret_cast<const unsigned char*>(payload.iv.constData())) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }

    QByteArray plaintext;
    plaintext.resize(payload.ciphertext.size());
    int outlen = 0;
    if (EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(plaintext.data()), &outlen,
                          reinterpret_cast<const unsigned char*>(payload.ciphertext.constData()), payload.ciphertext.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }
    int totalLen = outlen;

    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, payload.tag.size(),
                            const_cast<void*>(reinterpret_cast<const void*>(payload.tag.constData()))) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return QByteArray();
    }

    int tmplen = 0;
    int ret = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(plaintext.data()) + outlen, &tmplen);
    EVP_CIPHER_CTX_free(ctx);

    if (ret <= 0) {
        // Tag mismatch or corrupted payload
        return QByteArray();
    }
    totalLen += tmplen;
    plaintext.resize(totalLen);
    if (ok) *ok = true;
    return plaintext;
}

bool CryptoHelper::isEncryptedFileContent(const QByteArray& fileData) {
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(fileData, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    QJsonObject obj = doc.object();
    return (obj.value("encrypted").toBool() && obj.contains("ciphertext"));
}

} // namespace NiceTerm

