#ifndef NICETERM_EMBEDDEDKEYCONFIG_H
#define NICETERM_EMBEDDEDKEYCONFIG_H

#include <QString>
#include <QJsonObject>
#include <QDateTime>
#include <QUuid>
#include "CryptoHelper.h"

namespace NiceTerm {

struct EmbeddedKeyConfig {
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString name;
    QString keyType = "SSH";
    QString privateKey;          // Plaintext PEM/OpenSSH key in memory (never written to unencrypted file)
    QString encryptedPrivateKey; // Optional scrypt+AES-256-GCM wrapped key (enc:scrypt:...)
    QString keyPassphrase;       // Optional passphrase for the OpenSSH key itself
    QString createdAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    bool isDoubleEncrypted() const {
        return !encryptedPrivateKey.isEmpty();
    }

    bool isLocked() const {
        return privateKey.isEmpty() && !encryptedPrivateKey.isEmpty();
    }

    bool isValid() const {
        return !id.trimmed().isEmpty() && !name.trimmed().isEmpty() &&
               (!privateKey.trimmed().isEmpty() || !encryptedPrivateKey.trimmed().isEmpty());
    }

    void scrubSecrets() {
        CryptoHelper::secureZero(privateKey);
        CryptoHelper::secureZero(keyPassphrase);
    }

    static QString detectKeyType(const QString& pem) {
        if (pem.contains("BEGIN OPENSSH PRIVATE KEY")) return "OpenSSH";
        if (pem.contains("BEGIN RSA PRIVATE KEY")) return "RSA";
        if (pem.contains("BEGIN EC PRIVATE KEY")) return "ECDSA";
        if (pem.contains("BEGIN DSA PRIVATE KEY")) return "DSA";
        if (pem.contains("BEGIN ENCRYPTED PRIVATE KEY")) return "PKCS#8 (Encrypted)";
        if (pem.contains("BEGIN PRIVATE KEY")) return "PKCS#8";
        return "SSH";
    }

    QJsonObject toJson() const {
        QJsonObject obj;
        obj["id"] = id;
        obj["name"] = name;
        obj["keyType"] = keyType.isEmpty() ? detectKeyType(privateKey) : keyType;
        if (!encryptedPrivateKey.isEmpty()) {
            obj["encryptedPrivateKey"] = encryptedPrivateKey;
        } else if (!privateKey.isEmpty()) {
            obj["privateKey"] = privateKey;
        }
        if (!keyPassphrase.isEmpty()) {
            obj["keyPassphrase"] = keyPassphrase;
        }
        obj["createdAt"] = createdAt;
        return obj;
    }

    static EmbeddedKeyConfig fromJson(const QJsonObject& obj) {
        EmbeddedKeyConfig k;
        k.id = obj.value("id").toString(k.id);
        k.name = obj.value("name").toString();
        k.keyType = obj.value("keyType").toString("SSH");
        k.encryptedPrivateKey = obj.value("encryptedPrivateKey").toString();
        k.privateKey = obj.value("privateKey").toString();
        k.keyPassphrase = obj.value("keyPassphrase").toString();
        k.createdAt = obj.value("createdAt").toString(k.createdAt);
        return k;
    }
};

} // namespace NiceTerm

#endif // NICETERM_EMBEDDEDKEYCONFIG_H
