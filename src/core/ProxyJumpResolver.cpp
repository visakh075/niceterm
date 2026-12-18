#include "ProxyJumpResolver.h"
#include "ConfigManager.h"
#include "EmbeddedKeyMaterializer.h"
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QSet>
#include <QTextStream>

namespace NiceTerm {

namespace {

const SessionConfig* findSessionByJumpToken(const QString& token, const QList<SessionConfig>& sessions) {
    QString t = token.trimmed();
    if (t.isEmpty()) return nullptr;

    // 1. Exact name or ID match
    for (const auto& s : sessions) {
        if (s.isRemoteSshOrSftp() && (s.name == t || s.id == t)) {
            return &s;
        }
    }
    // 2. Case-insensitive name match
    for (const auto& s : sessions) {
        if (s.isRemoteSshOrSftp() && s.name.compare(t, Qt::CaseInsensitive) == 0) {
            return &s;
        }
    }
    return nullptr;
}

QString sanitizeAlias(const QString& raw, int index) {
    QString out;
    out.reserve(raw.size());
    for (QChar ch : raw) {
        if (ch.isLetterOrNumber() || ch == '_' || ch == '-' || ch == '.') {
            out.append(ch);
        } else {
            out.append('_');
        }
    }
    if (out.isEmpty()) {
        out = QString("niceterm_jump_%1").arg(index);
    }
    return out;
}

QString quoteSshConfigValue(const QString& v) {
    QString escaped = v;
    escaped.replace('"', "\\\"");
    return "\"" + escaped + "\"";
}

} // namespace

ProxyJumpResolver::ProxyJumpResolver(QObject* parent)
    : QObject(parent)
{
}

ProxyJumpResolver::~ProxyJumpResolver() {
    cleanup();
}

bool ProxyJumpResolver::resolve(const SessionConfig& targetConfig,
                                const QList<SessionConfig>& allSessions,
                                const QString& vaultPassphrase,
                                QString* errorOut) {
    cleanup();

    if (targetConfig.proxyType != "ProxyJump" || targetConfig.proxyJump.trimmed().isEmpty()) {
        return true;
    }

    QStringList configBlocks;
    QSet<QString> visitedIds;
    if (!targetConfig.id.isEmpty()) {
        visitedIds.insert(targetConfig.id);
    }

    int aliasCounter = 0;

    std::function<bool(const QString&, QStringList&)> resolveHopList;
    resolveHopList = [&](const QString& rawJump, QStringList& outHops) -> bool {
        const QStringList tokens = rawJump.split(',', Qt::SkipEmptyParts);
        for (const QString& rawToken : tokens) {
            QString token = rawToken.trimmed();
            if (token.isEmpty()) continue;

            const SessionConfig* match = findSessionByJumpToken(token, allSessions);
            if (!match) {
                outHops.append(token);
                continue;
            }

            if (!match->id.isEmpty() && visitedIds.contains(match->id)) {
                if (errorOut) {
                    *errorOut = QString("Cyclic ProxyJump reference detected for session '%1'.").arg(match->name);
                }
                return false;
            }
            if (!match->id.isEmpty()) {
                visitedIds.insert(match->id);
            }

            QString alias = sanitizeAlias(match->name, ++aliasCounter);
            QString block;
            QTextStream ts(&block);
            ts << "Host " << alias << "\n";
            ts << "    HostName " << match->host << "\n";
            ts << "    Port " << (match->port > 0 ? match->port : 22) << "\n";
            if (!match->username.isEmpty()) {
                ts << "    User " << match->username << "\n";
            }

            if (!match->embeddedKeyId.isEmpty()) {
                EmbeddedKeyConfig embKey = ConfigManager::instance().getEmbeddedKey(match->embeddedKeyId);
                if (!embKey.isValid()) {
                    if (errorOut) {
                        *errorOut = QString("Embedded SSH key for jump host '%1' was not found in vault.").arg(match->name);
                    }
                    return false;
                }
                auto* mat = new EmbeddedKeyMaterializer(this);
                QString matErr;
                if (!mat->materialize(embKey, vaultPassphrase, &matErr)) {
                    embKey.scrubSecrets();
                    if (errorOut) *errorOut = matErr;
                    return false;
                }
                embKey.scrubSecrets();
                m_materializers.append(mat);
                ts << "    IdentityFile " << quoteSshConfigValue(mat->tempKeyPath()) << "\n";
                ts << "    IdentitiesOnly yes\n";
            } else if (!match->keyPath.isEmpty()) {
                ts << "    IdentityFile " << quoteSshConfigValue(match->keyPath) << "\n";
                ts << "    IdentitiesOnly yes\n";
            }

            if (match->proxyType == "ProxyJump" && !match->proxyJump.trimmed().isEmpty()) {
                QStringList nestedHops;
                if (!resolveHopList(match->proxyJump, nestedHops)) {
                    return false;
                }
                if (!nestedHops.isEmpty()) {
                    ts << "    ProxyJump " << nestedHops.join(',') << "\n";
                }
            } else if (match->proxyType == "ProxyCommand" && !match->proxyCommand.trimmed().isEmpty()) {
                ts << "    ProxyCommand " << match->proxyCommand << "\n";
            }

            if (match->keepaliveInterval > 0) {
                ts << "    ServerAliveInterval " << match->keepaliveInterval << "\n";
            }
            if (match->forwardAgent) {
                ts << "    ForwardAgent yes\n";
            }
            if (match->compression) {
                ts << "    Compression yes\n";
            }

            configBlocks.append(block);
            outHops.append(alias);
        }
        return true;
    };

    QStringList finalHops;
    if (!resolveHopList(targetConfig.proxyJump, finalHops)) {
        cleanup();
        return false;
    }

    m_resolvedJumpArg = finalHops.join(',');

    // If any hop resolved to a NiceTerm session, write an ephemeral 0600 ssh_config
    // with NiceTerm blocks FIRST (first-match-wins over OS ~/.ssh/config).
    if (!configBlocks.isEmpty()) {
        QString baseDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (baseDir.isEmpty() || !QFileInfo(baseDir).isWritable()) {
            baseDir = QDir::tempPath();
        }
        QDir().mkpath(baseDir);

        QTemporaryFile tmp(baseDir + "/niceterm_sshcfg_XXXXXX");
        tmp.setAutoRemove(false);
        if (!tmp.open()) {
            cleanup();
            if (errorOut) *errorOut = "Failed to create temporary SSH config for ProxyJump.";
            return false;
        }
        QString path = tmp.fileName();
        tmp.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

        QByteArray content;
        content.append("# Ephemeral NiceTerm ProxyJump configuration (NiceTerm priority)\n");
        for (const QString& b : configBlocks) {
            content.append(b.toUtf8());
            content.append('\n');
        }
        if (!targetConfig.customConfigFile.trimmed().isEmpty()) {
            content.append("Include ");
            content.append(quoteSshConfigValue(targetConfig.customConfigFile.trimmed()).toUtf8());
            content.append('\n');
        } else {
            content.append("Include ~/.ssh/config\n");
        }

        qint64 written = tmp.write(content);
        tmp.flush();
        tmp.close();
        if (written <= 0) {
            QFile::remove(path);
            cleanup();
            if (errorOut) *errorOut = "Failed to write temporary SSH config for ProxyJump.";
            return false;
        }
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        m_tempConfigPath = path;
    }

    return true;
}

void ProxyJumpResolver::cleanup() {
    for (auto* mat : m_materializers) {
        if (mat) {
            mat->cleanup();
            mat->deleteLater();
        }
    }
    m_materializers.clear();

    if (!m_tempConfigPath.isEmpty()) {
        QFile::remove(m_tempConfigPath);
        m_tempConfigPath.clear();
    }
    m_resolvedJumpArg.clear();
}

} // namespace NiceTerm
