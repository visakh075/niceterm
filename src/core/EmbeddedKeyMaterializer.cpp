#include "EmbeddedKeyMaterializer.h"
#include "CryptoHelper.h"
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QFile>
#include <QFileInfo>
#include <QDir>

#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>
#include <vector>
#endif

namespace NiceTerm {

EmbeddedKeyMaterializer::EmbeddedKeyMaterializer(QObject* parent)
    : QObject(parent)
{
}

EmbeddedKeyMaterializer::~EmbeddedKeyMaterializer() {
    cleanup();
}

bool EmbeddedKeyMaterializer::materialize(const EmbeddedKeyConfig& keyConfig,
                                          const QString& vaultPassphrase,
                                          QString* errorOut) {
    cleanup();

    QByteArray plainKeyBytes;
    if (!keyConfig.privateKey.isEmpty()) {
        plainKeyBytes = keyConfig.privateKey.toUtf8();
    } else if (!keyConfig.encryptedPrivateKey.isEmpty()) {
        if (vaultPassphrase.isEmpty()) {
            if (errorOut) *errorOut = "Vault passphrase is required to unlock this embedded key.";
            return false;
        }
        bool ok = false;
        plainKeyBytes = CryptoHelper::decryptVaultSecret(keyConfig.encryptedPrivateKey, vaultPassphrase, &ok);
        if (!ok || plainKeyBytes.isEmpty()) {
            CryptoHelper::secureZero(plainKeyBytes);
            if (errorOut) *errorOut = "Failed to decrypt embedded key (invalid vault passphrase).";
            return false;
        }
    } else {
        if (errorOut) *errorOut = "Embedded key contains no private key data.";
        return false;
    }

    if (!plainKeyBytes.endsWith('\n')) {
        plainKeyBytes.append('\n');
    }

    // Prefer RAM-backed runtime directory (tmpfs on Linux) so key never hits persistent flash/disk
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (baseDir.isEmpty() || !QFileInfo(baseDir).isWritable()) {
        baseDir = QDir::tempPath();
    }
    QDir().mkpath(baseDir);

    QTemporaryFile tmp(baseDir + "/niceterm_key_XXXXXX");
    tmp.setAutoRemove(false);
    if (!tmp.open()) {
        CryptoHelper::secureZero(plainKeyBytes);
        if (errorOut) *errorOut = "Failed to create temporary key file.";
        return false;
    }

    QString path = tmp.fileName();
    tmp.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    qint64 written = tmp.write(plainKeyBytes);
    tmp.flush();
    tmp.close();
    CryptoHelper::secureZero(plainKeyBytes);

    if (written <= 0) {
        QFile::remove(path);
        if (errorOut) *errorOut = "Failed to write temporary key file.";
        return false;
    }

    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#ifdef Q_OS_WIN
    {
        HANDLE token = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
            DWORD len = 0;
            GetTokenInformation(token, TokenUser, nullptr, 0, &len);
            if (len > 0) {
                std::vector<BYTE> buf(len);
                if (GetTokenInformation(token, TokenUser, buf.data(), len, &len)) {
                    auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
                    EXPLICIT_ACCESSW ea {};
                    ea.grfAccessPermissions = GENERIC_READ | GENERIC_WRITE | DELETE;
                    ea.grfAccessMode = SET_ACCESS;
                    ea.grfInheritance = NO_INHERITANCE;
                    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
                    ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
                    ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(tu->User.Sid);

                    PACL newDacl = nullptr;
                    if (SetEntriesInAclW(1, &ea, nullptr, &newDacl) == ERROR_SUCCESS && newDacl) {
                        std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
                        SetNamedSecurityInfoW(
                            const_cast<LPWSTR>(nativePath.c_str()),
                            SE_FILE_OBJECT,
                            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                            nullptr, nullptr, newDacl, nullptr);
                        LocalFree(newDacl);
                    }
                }
            }
            CloseHandle(token);
        }
    }
#endif
    m_tempKeyPath = path;
    return true;
}

void EmbeddedKeyMaterializer::cleanup() {
    if (m_tempKeyPath.isEmpty()) return;

    QFile f(m_tempKeyPath);
    if (f.exists()) {
        if (f.open(QIODevice::ReadWrite)) {
            qint64 sz = f.size();
            if (sz > 0) {
                QByteArray zeros(static_cast<int>(qMin<qint64>(sz, 65536)), '\0');
                f.seek(0);
                qint64 remaining = sz;
                while (remaining > 0) {
                    qint64 chunk = qMin<qint64>(remaining, zeros.size());
                    f.write(zeros.constData(), chunk);
                    remaining -= chunk;
                }
                f.flush();
            }
            f.close();
        }
        QFile::remove(m_tempKeyPath);
    }
    m_tempKeyPath.clear();
}

} // namespace NiceTerm
