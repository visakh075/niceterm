#include "ConfigManager.h"
#include "AppConfig.h"
#include "CryptoHelper.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>

namespace NiceTerm {

namespace {

QString normalizeFolderPath(const QString& path) {
    QString clean = path.trimmed();
    while (clean.startsWith('/')) clean.remove(0, 1);
    while (clean.endsWith('/')) clean.chop(1);
    return clean;
}

QString parentFolderPath(const QString& folderPath) {
    int lastSlash = folderPath.lastIndexOf('/');
    return (lastSlash != -1) ? folderPath.left(lastSlash) : QString();
}

} // namespace

ConfigManager::ConfigManager(QObject* parent) : QObject(parent) {
    m_currentFilePath = defaultStoragePath();
}

ConfigManager& ConfigManager::instance() {
    static ConfigManager inst;
    return inst;
}

QString ConfigManager::defaultStoragePath() const {
    QString p = AppConfig::instance().sessionConfigPath;
    if (!p.isEmpty()) {
        return p;
    }
    return AppConfig::defaultSessionsPath();
}

bool ConfigManager::isFileEncrypted(const QString& filePath) const {
    QString targetPath = filePath.isEmpty() ? m_currentFilePath : filePath;
    QFile file(targetPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QByteArray data = file.readAll();
    return CryptoHelper::isEncryptedFileContent(data);
}

bool ConfigManager::load(const QString& filePath, const QString& passphrase) {
    QString targetPath = filePath.isEmpty() ? m_currentFilePath : filePath;
    m_currentFilePath = targetPath;

    QFile file(targetPath);
    if (!file.exists()) {
        populateDefaultSamples();
        save(targetPath);
        emit configLoaded();
        return true;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open config file for reading:" << targetPath;
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    bool isEncrypted = CryptoHelper::isEncryptedFileContent(data);
    QJsonObject root;

    if (isEncrypted) {
        QString passToUse = passphrase;
        if (passToUse.isEmpty()) {
            passToUse = m_filePassphrase;
        }
        if (passToUse.isEmpty() && passphrase.isNull()) {
            passToUse = qEnvironmentVariable("NICETERM_FILE_PASSPHRASE");
        }
        if (passToUse.isEmpty()) {
            // If the sessions file is already unlocked and loaded in memory for this path, preserve it
            if (!m_sessions.isEmpty() && m_currentFilePath == targetPath) {
                return true;
            }
            qWarning() << "Cannot load encrypted config file without passphrase:" << targetPath;
            return false;
        }

        QJsonDocument encDoc = QJsonDocument::fromJson(data);
        if (!encDoc.isObject()) return false;

        EncryptedPayload payload = EncryptedPayload::fromJson(encDoc.object());
        bool ok = false;
        QByteArray plainBytes = CryptoHelper::decryptPayload(payload, passToUse, &ok);
        if (!ok || plainBytes.isEmpty()) {
            qWarning() << "Decryption failed for session file:" << targetPath;
            return false;
        }

        QJsonParseError parseError;
        QJsonDocument plainDoc = QJsonDocument::fromJson(plainBytes, &parseError);
        CryptoHelper::secureZero(plainBytes);
        if (parseError.error != QJsonParseError::NoError || !plainDoc.isObject()) {
            qWarning() << "Failed to parse decrypted JSON config:" << parseError.errorString();
            return false;
        }
        root = plainDoc.object();

        m_filePassphrase = passToUse;
        m_isLocked = true;
        CryptoHelper::setMasterPassword(m_filePassphrase);
        qputenv("NICETERM_FILE_PASSPHRASE", m_filePassphrase.toUtf8());
    } else {
        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            qWarning() << "Failed to parse JSON config:" << parseError.errorString();
            return false;
        }
        root = doc.object();

        m_filePassphrase.clear();
        m_isLocked = false;
        CryptoHelper::clearMasterPassword();
    }

    m_sessions.clear();
    m_folders.clear();
    m_workspaces.clear();
    scrubAllKeySecrets();
    m_keys.clear();

    if (root.contains("folders") && root["folders"].isArray()) {
        QJsonArray foldersArray = root["folders"].toArray();
        for (const auto& f : foldersArray) {
            QString folder = f.toString().trimmed();
            if (!folder.isEmpty() && !m_folders.contains(folder)) {
                m_folders.append(folder);
            }
        }
    }

    if (root.contains("sessions") && root["sessions"].isArray()) {
        QJsonArray sessionsArray = root["sessions"].toArray();
        for (const auto& s : sessionsArray) {
            if (s.isObject()) {
                SessionConfig cfg = SessionConfig::fromJson(s.toObject());
                m_sessions.append(cfg);
                if (!cfg.folder.isEmpty() && !m_folders.contains(cfg.folder)) {
                    m_folders.append(cfg.folder);
                }
            }
        }
    }

    if (root.contains("workspaces") && root["workspaces"].isArray()) {
        QJsonArray wsArray = root["workspaces"].toArray();
        for (const auto& w : wsArray) {
            if (w.isObject()) {
                m_workspaces.append(WorkspaceConfig::fromJson(w.toObject()));
            }
        }
    }

    if (root.contains("keys") && root["keys"].isArray()) {
        QJsonArray keysArray = root["keys"].toArray();
        for (const auto& k : keysArray) {
            if (k.isObject()) {
                m_keys.append(EmbeddedKeyConfig::fromJson(k.toObject()));
            }
        }
    }

    qInfo().noquote() << QString("[ConfigManager] Loaded %1 (%2, %3 sessions, %4 workspaces, %5 keys)")
                             .arg(targetPath,
                                  isEncrypted ? "encrypted" : "plain")
                             .arg(m_sessions.size())
                             .arg(m_workspaces.size())
                             .arg(m_keys.size());
    emit configLoaded();
    return true;
}

bool ConfigManager::save(const QString& filePath, const QString& passphrase) {
    QString targetPath = filePath.isEmpty() ? m_currentFilePath : filePath;
    QFileInfo fileInfo(targetPath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        QDir().mkpath(dir.absolutePath());
    }

    if (!passphrase.isEmpty()) {
        m_filePassphrase = passphrase;
        m_isLocked = true;
        CryptoHelper::setMasterPassword(m_filePassphrase);
    }

    // Build plain inner representation
    QJsonObject innerRoot;
    innerRoot["formatVersion"] = 3;
    innerRoot["encrypted"] = false;

    QJsonArray foldersArray;
    for (const auto& f : m_folders) {
        foldersArray.append(f);
    }
    innerRoot["folders"] = foldersArray;

    QJsonArray sessionsArray;
    for (const auto& s : m_sessions) {
        sessionsArray.append(s.toJson());
    }
    innerRoot["sessions"] = sessionsArray;

    QJsonArray workspacesArray;
    for (const auto& w : m_workspaces) {
        workspacesArray.append(w.toJson(!(m_isLocked && !m_filePassphrase.isEmpty())));
    }
    innerRoot["workspaces"] = workspacesArray;

    bool encryptingFile = (m_isLocked && !m_filePassphrase.isEmpty());
    if (encryptingFile) {
        QJsonArray keysArray;
        for (const auto& k : m_keys) {
            keysArray.append(k.toJson());
        }
        innerRoot["keys"] = keysArray;
    } else if (!m_keys.isEmpty()) {
        qWarning() << "Refusing to write unencrypted embedded SSH keys to" << targetPath
                   << "- lock/encrypt the session file first.";
    }

    QByteArray finalData;
    if (encryptingFile) {
        QJsonDocument innerDoc(innerRoot);
        QByteArray plainJson = innerDoc.toJson(QJsonDocument::Compact);
        EncryptedPayload payload = CryptoHelper::encryptPayload(plainJson, m_filePassphrase);
        CryptoHelper::secureZero(plainJson);
        if (!payload.valid) {
            qWarning() << "Failed to encrypt session config file:" << targetPath;
            return false;
        }
        QJsonDocument outerDoc(payload.toJson());
        finalData = outerDoc.toJson(QJsonDocument::Indented);
    } else {
        QJsonDocument doc(innerRoot);
        finalData = doc.toJson(QJsonDocument::Indented);
    }

    QString tempPath = targetPath + ".tmp";
    QFile tempFile(tempPath);
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Failed to open temp config file for writing:" << tempPath;
        return false;
    }

    tempFile.write(finalData);
    tempFile.close();

    // Atomic replace
    if (QFile::exists(targetPath)) {
        QFile::remove(targetPath);
    }
    return tempFile.rename(targetPath);
}

bool ConfigManager::createNewSessionFile(const QString& filePath, const QString& passphrase) {
    m_sessions.clear();
    m_folders.clear();
    m_workspaces.clear();
    scrubAllKeySecrets();
    m_keys.clear();
    populateDefaultSamples();

    m_currentFilePath = filePath;
    m_filePassphrase = passphrase;
    m_isLocked = !passphrase.isEmpty();
    if (m_isLocked) {
        CryptoHelper::setMasterPassword(passphrase);
    } else {
        CryptoHelper::clearMasterPassword();
    }

    bool ok = save(filePath);
    if (ok) {
        emit configLoaded();
    }
    return ok;
}

void ConfigManager::setFilePassphrase(const QString& passphrase) {
    m_filePassphrase = passphrase;
    m_isLocked = !passphrase.isEmpty();
    if (m_isLocked) {
        CryptoHelper::setMasterPassword(passphrase);
        qputenv("NICETERM_FILE_PASSPHRASE", passphrase.toUtf8());
    } else {
        CryptoHelper::clearMasterPassword();
        qunsetenv("NICETERM_FILE_PASSPHRASE");
    }
}

QString ConfigManager::filePassphrase() const {
    if (!m_filePassphrase.isEmpty()) {
        return m_filePassphrase;
    }
    return qEnvironmentVariable("NICETERM_FILE_PASSPHRASE");
}

bool ConfigManager::hasFilePassphrase() const {
    return !m_filePassphrase.isEmpty() || !qEnvironmentVariable("NICETERM_FILE_PASSPHRASE").isEmpty();
}

void ConfigManager::clearFilePassphrase() {
    m_filePassphrase.clear();
    m_isLocked = false;
    CryptoHelper::clearMasterPassword();
    qunsetenv("NICETERM_FILE_PASSPHRASE");
}

bool ConfigManager::isFileLocked() const {
    return m_isLocked;
}

void ConfigManager::setFileLocked(bool locked) {
    m_isLocked = locked;
    if (!locked) {
        m_filePassphrase.clear();
        CryptoHelper::clearMasterPassword();
    }
}

QString ConfigManager::currentFilePath() const {
    return m_currentFilePath;
}

void ConfigManager::setCurrentFilePath(const QString& path) {
    m_currentFilePath = path;
}

void ConfigManager::addSession(const SessionConfig& session) {
    m_sessions.append(session);
    if (!session.folder.isEmpty() && !m_folders.contains(session.folder)) {
        m_folders.append(session.folder);
    }
    save();
    emit sessionAdded(session);
}

void ConfigManager::updateSession(const SessionConfig& session) {
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == session.id) {
            m_sessions[i] = session;
            save();
            emit sessionUpdated(session);
            return;
        }
    }
    // If not found, add it
    addSession(session);
}

void ConfigManager::addOrUpdateSession(const SessionConfig& session) {
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == session.id || 
            (m_sessions[i].name == session.name && m_sessions[i].folder == session.folder)) {
            SessionConfig updated = session;
            updated.id = m_sessions[i].id; // Retain existing UUID
            // Preserve existing saved password if imported config has none
            if (updated.password.isEmpty() && !m_sessions[i].password.isEmpty()) {
                updated.password = m_sessions[i].password;
                if (updated.authType == "interactive") {
                    updated.authType = m_sessions[i].authType;
                }
            }
            m_sessions[i] = updated;
            save();
            emit sessionUpdated(updated);
            return;
        }
    }
    addSession(session);
}

bool ConfigManager::updateSessionPort(const QString& sessionId, const QString& newPortName) {
    if (sessionId.isEmpty() || newPortName.isEmpty()) return false;
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            if (m_sessions[i].portName != newPortName) {
                m_sessions[i].portName = newPortName;
                save();
                emit sessionUpdated(m_sessions[i]);
                return true;
            }
            return false;
        }
    }
    return false;
}

void ConfigManager::removeSession(const QString& sessionId) {
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            m_sessions.removeAt(i);
            save();
            emit sessionRemoved(sessionId);
            return;
        }
    }
}

bool ConfigManager::renameSession(const QString& sessionId, const QString& newName) {
    QString cleanName = newName.trimmed();
    if (cleanName.isEmpty()) return false;

    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            if (m_sessions[i].name == cleanName) return true;
            m_sessions[i].name = cleanName;
            save();
            emit sessionUpdated(m_sessions[i]);
            return true;
        }
    }
    return false;
}

bool ConfigManager::moveSession(const QString& sessionId, const QString& targetFolder) {
    QString cleanFolder = normalizeFolderPath(targetFolder);

    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            if (m_sessions[i].folder == cleanFolder) return true;
            m_sessions[i].folder = cleanFolder;
            if (!cleanFolder.isEmpty() && !m_folders.contains(cleanFolder)) {
                m_folders.append(cleanFolder);
            }
            save();
            emit sessionUpdated(m_sessions[i]);
            return true;
        }
    }
    return false;
}

bool ConfigManager::moveSessionTo(const QString& sessionId, const QString& targetFolder,
                                  const QString& anchorSessionId, bool insertBefore) {
    QString cleanFolder = normalizeFolderPath(targetFolder);

    int srcIdx = -1;
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            srcIdx = i;
            break;
        }
    }
    if (srcIdx == -1) return false;

    QString effectiveAnchor = (anchorSessionId == sessionId) ? QString() : anchorSessionId;
    SessionConfig moved = m_sessions[srcIdx];
    bool folderChanged = (moved.folder != cleanFolder);
    moved.folder = cleanFolder;

    QList<SessionConfig> next = m_sessions;
    next.removeAt(srcIdx);

    int targetIdx = next.size();
    if (!effectiveAnchor.isEmpty()) {
        int anchorIdx = -1;
        for (int i = 0; i < next.size(); ++i) {
            if (next[i].id == effectiveAnchor) {
                anchorIdx = i;
                break;
            }
        }
        if (anchorIdx != -1) {
            targetIdx = insertBefore ? anchorIdx : (anchorIdx + 1);
        } else if (!folderChanged) {
            targetIdx = srcIdx;
        }
    } else if (insertBefore) {
        for (int i = 0; i < next.size(); ++i) {
            if (next[i].folder == cleanFolder) {
                targetIdx = i;
                break;
            }
        }
    } else if (!folderChanged) {
        targetIdx = srcIdx;
    }

    next.insert(targetIdx, moved);

    bool orderChanged = (next.size() != m_sessions.size());
    if (!orderChanged) {
        for (int i = 0; i < next.size(); ++i) {
            if (next[i].id != m_sessions[i].id) {
                orderChanged = true;
                break;
            }
        }
    }

    bool folderAddedNow = (!cleanFolder.isEmpty() && !m_folders.contains(cleanFolder));
    if (!folderChanged && !orderChanged && !folderAddedNow) {
        return true;
    }

    if (folderAddedNow) {
        m_folders.append(cleanFolder);
    }
    m_sessions = next;
    save();
    emit sessionsReordered();
    return true;
}

bool ConfigManager::moveSessionStep(const QString& sessionId, int direction) {
    if (direction == 0) return false;

    int srcIdx = -1;
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].id == sessionId) {
            srcIdx = i;
            break;
        }
    }
    if (srcIdx == -1) return false;

    const QString folder = m_sessions[srcIdx].folder;
    QList<int> sameFolderIndices;
    int posInFolder = -1;
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].folder == folder) {
            if (i == srcIdx) posInFolder = sameFolderIndices.size();
            sameFolderIndices.append(i);
        }
    }

    if (direction < 0) {
        if (posInFolder <= 0) return false;
        const QString anchorId = m_sessions[sameFolderIndices[posInFolder - 1]].id;
        return moveSessionTo(sessionId, folder, anchorId, true);
    } else {
        if (posInFolder < 0 || posInFolder + 1 >= sameFolderIndices.size()) return false;
        const QString anchorId = m_sessions[sameFolderIndices[posInFolder + 1]].id;
        return moveSessionTo(sessionId, folder, anchorId, false);
    }
}

SessionConfig ConfigManager::getSession(const QString& sessionId) const {
    for (const auto& s : m_sessions) {
        if (s.id == sessionId) {
            return s;
        }
    }
    return SessionConfig();
}

bool ConfigManager::hasSession(const QString& sessionId) const {
    for (const auto& s : m_sessions) {
        if (s.id == sessionId) {
            return true;
        }
    }
    return false;
}

QList<SessionConfig> ConfigManager::sessions() const {
    return m_sessions;
}

QList<SessionConfig> ConfigManager::sessionsInFolder(const QString& folder) const {
    QList<SessionConfig> result;
    for (const auto& s : m_sessions) {
        if (s.folder == folder) {
            result.append(s);
        }
    }
    return result;
}

void ConfigManager::addFolder(const QString& folderPath) {
    QString clean = folderPath.trimmed();
    while (clean.startsWith('/')) clean.remove(0, 1);
    while (clean.endsWith('/')) clean.chop(1);
    if (!clean.isEmpty() && !m_folders.contains(clean)) {
        m_folders.append(clean);
        save();
        emit folderAdded(clean);
    }
}

void ConfigManager::removeFolder(const QString& folderPath) {
    bool changed = false;
    QString subPrefix = folderPath + "/";

    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].folder == folderPath || m_sessions[i].folder.startsWith(subPrefix)) {
            m_sessions[i].folder.clear();
            changed = true;
        }
    }

    for (int i = m_folders.size() - 1; i >= 0; --i) {
        if (m_folders[i] == folderPath || m_folders[i].startsWith(subPrefix)) {
            m_folders.removeAt(i);
            changed = true;
        }
    }

    if (changed) {
        save();
        emit folderRemoved(folderPath);
    }
}

bool ConfigManager::renameFolder(const QString& oldFolderPath, const QString& newFolderPath) {
    QString oldClean = oldFolderPath.trimmed();
    while (oldClean.startsWith('/')) oldClean.remove(0, 1);
    while (oldClean.endsWith('/')) oldClean.chop(1);

    QString newClean = newFolderPath.trimmed();
    while (newClean.startsWith('/')) newClean.remove(0, 1);
    while (newClean.endsWith('/')) newClean.chop(1);

    if (oldClean.isEmpty() || newClean.isEmpty()) return false;
    if (oldClean == newClean) return true;

    // Cycle check: cannot rename/move a folder into its own descendant
    if (newClean.startsWith(oldClean + "/")) {
        return false;
    }

    bool folderExists = m_folders.contains(oldClean);
    QString oldPrefix = oldClean + "/";

    // Update folders
    for (int i = 0; i < m_folders.size(); ++i) {
        if (m_folders[i] == oldClean) {
            m_folders[i] = newClean;
            folderExists = true;
        } else if (m_folders[i].startsWith(oldPrefix)) {
            QString suffix = m_folders[i].mid(oldClean.length());
            m_folders[i] = newClean + suffix;
            folderExists = true;
        }
    }

    if (!folderExists) {
        return false;
    }

    // Remove any duplicates
    m_folders.removeDuplicates();

    // Ensure parent folders of newClean exist in m_folders if nested
    QStringList parts = newClean.split('/', Qt::SkipEmptyParts);
    QString curPath;
    for (int i = 0; i < parts.size() - 1; ++i) {
        curPath = curPath.isEmpty() ? parts[i] : (curPath + "/" + parts[i]);
        if (!m_folders.contains(curPath)) {
            m_folders.append(curPath);
        }
    }

    // Update sessions
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions[i].folder == oldClean) {
            m_sessions[i].folder = newClean;
            emit sessionUpdated(m_sessions[i]);
        } else if (m_sessions[i].folder.startsWith(oldPrefix)) {
            QString suffix = m_sessions[i].folder.mid(oldClean.length());
            m_sessions[i].folder = newClean + suffix;
            emit sessionUpdated(m_sessions[i]);
        }
    }

    save();
    emit folderRenamed(oldClean, newClean);
    return true;
}

QStringList ConfigManager::siblingFolders(const QString& folderPath) const {
    QString clean = normalizeFolderPath(folderPath);
    QString parent = parentFolderPath(clean);
    QStringList siblings;
    for (const auto& f : m_folders) {
        if (parentFolderPath(f) == parent && !siblings.contains(f)) {
            siblings.append(f);
        }
    }
    return siblings;
}

bool ConfigManager::moveFolderTo(const QString& folderPath, const QString& targetParentFolder,
                                 const QString& anchorFolderPath, bool insertBefore) {
    QString cleanFolder = normalizeFolderPath(folderPath);
    QString cleanParent = normalizeFolderPath(targetParentFolder);
    QString cleanAnchor = normalizeFolderPath(anchorFolderPath);

    if (cleanFolder.isEmpty() || !m_folders.contains(cleanFolder)) {
        return false;
    }

    // Cycle check: cannot move a folder into itself or its own descendant
    if (cleanParent == cleanFolder || cleanParent.startsWith(cleanFolder + "/")) {
        return false;
    }

    if (cleanAnchor == cleanFolder || cleanAnchor.startsWith(cleanFolder + "/")) {
        cleanAnchor.clear();
    }

    QString folderName = cleanFolder.split('/', Qt::SkipEmptyParts).last();
    QString newPath = cleanParent.isEmpty() ? folderName : (cleanParent + "/" + folderName);
    bool pathChanged = (newPath != cleanFolder);

    if (pathChanged && m_folders.contains(newPath)) {
        return false;
    }

    QStringList nextFolders = m_folders;
    QList<SessionConfig> nextSessions = m_sessions;

    if (pathChanged) {
        QString oldPrefix = cleanFolder + "/";
        for (int i = 0; i < nextFolders.size(); ++i) {
            if (nextFolders[i] == cleanFolder) {
                nextFolders[i] = newPath;
            } else if (nextFolders[i].startsWith(oldPrefix)) {
                nextFolders[i] = newPath + nextFolders[i].mid(cleanFolder.length());
            }
        }
        nextFolders.removeDuplicates();

        QStringList parts = newPath.split('/', Qt::SkipEmptyParts);
        QString curPath;
        for (int i = 0; i < parts.size() - 1; ++i) {
            curPath = curPath.isEmpty() ? parts[i] : (curPath + "/" + parts[i]);
            if (!nextFolders.contains(curPath)) {
                nextFolders.append(curPath);
            }
        }

        for (int i = 0; i < nextSessions.size(); ++i) {
            if (nextSessions[i].folder == cleanFolder) {
                nextSessions[i].folder = newPath;
            } else if (nextSessions[i].folder.startsWith(oldPrefix)) {
                nextSessions[i].folder = newPath + nextSessions[i].folder.mid(cleanFolder.length());
            }
        }
    }

    if (!cleanAnchor.isEmpty() && nextFolders.contains(cleanAnchor)) {
        QString newPrefix = newPath + "/";
        QStringList movedBlock;
        QStringList remaining;
        movedBlock.reserve(nextFolders.size());
        remaining.reserve(nextFolders.size());

        for (const auto& f : nextFolders) {
            if (f == newPath || f.startsWith(newPrefix)) {
                movedBlock.append(f);
            } else {
                remaining.append(f);
            }
        }

        int anchorIdx = remaining.indexOf(cleanAnchor);
        if (anchorIdx != -1) {
            int insertIdx = anchorIdx;
            if (!insertBefore) {
                insertIdx = anchorIdx + 1;
                QString anchorPrefix = cleanAnchor + "/";
                while (insertIdx < remaining.size() && remaining[insertIdx].startsWith(anchorPrefix)) {
                    ++insertIdx;
                }
            }
            for (int i = 0; i < movedBlock.size(); ++i) {
                remaining.insert(insertIdx + i, movedBlock[i]);
            }
            nextFolders = remaining;
        }
    }

    if (!pathChanged && nextFolders == m_folders) {
        return true;
    }

    m_folders = nextFolders;
    m_sessions = nextSessions;
    save();

    if (pathChanged) {
        emit folderRenamed(cleanFolder, newPath);
    } else {
        emit foldersReordered();
    }
    return true;
}

bool ConfigManager::moveFolderStep(const QString& folderPath, int direction) {
    if (direction == 0) return false;
    QString clean = normalizeFolderPath(folderPath);
    QString parent = parentFolderPath(clean);
    QStringList siblings = siblingFolders(clean);
    int pos = siblings.indexOf(clean);
    if (pos == -1) return false;

    if (direction < 0) {
        if (pos <= 0) return false;
        return moveFolderTo(clean, parent, siblings[pos - 1], true);
    } else {
        if (pos + 1 >= siblings.size()) return false;
        return moveFolderTo(clean, parent, siblings[pos + 1], false);
    }
}

QStringList ConfigManager::folders() const {
    return m_folders;
}

void ConfigManager::addOrUpdateWorkspace(const WorkspaceConfig& workspace) {
    for (int i = 0; i < m_workspaces.size(); ++i) {
        if (m_workspaces[i].id == workspace.id) {
            m_workspaces[i] = workspace;
            emit workspacesChanged();
            return;
        }
    }
    m_workspaces.append(workspace);
    emit workspacesChanged();
}

void ConfigManager::removeWorkspace(const QString& workspaceId) {
    for (int i = 0; i < m_workspaces.size(); ++i) {
        if (m_workspaces[i].id == workspaceId) {
            m_workspaces.removeAt(i);
            emit workspacesChanged();
            return;
        }
    }
}

WorkspaceConfig ConfigManager::getWorkspace(const QString& workspaceId) const {
    for (const auto& w : m_workspaces) {
        if (w.id == workspaceId) return w;
    }
    return WorkspaceConfig();
}

bool ConfigManager::hasWorkspace(const QString& workspaceId) const {
    for (const auto& w : m_workspaces) {
        if (w.id == workspaceId) return true;
    }
    return false;
}

QList<WorkspaceConfig> ConfigManager::workspaces() const {
    return m_workspaces;
}

void ConfigManager::addOrUpdateEmbeddedKey(const EmbeddedKeyConfig& key) {
    if (!key.isValid()) return;
    for (int i = 0; i < m_keys.size(); ++i) {
        if (m_keys[i].id == key.id) {
            m_keys[i].scrubSecrets();
            m_keys[i] = key;
            save();
            emit embeddedKeysChanged();
            return;
        }
    }
    m_keys.append(key);
    save();
    emit embeddedKeysChanged();
}

void ConfigManager::removeEmbeddedKey(const QString& keyId) {
    for (int i = 0; i < m_keys.size(); ++i) {
        if (m_keys[i].id == keyId) {
            m_keys[i].scrubSecrets();
            m_keys.removeAt(i);
            save();
            emit embeddedKeysChanged();
            return;
        }
    }
}

EmbeddedKeyConfig ConfigManager::getEmbeddedKey(const QString& keyId) const {
    for (const auto& k : m_keys) {
        if (k.id == keyId) return k;
    }
    return EmbeddedKeyConfig();
}

bool ConfigManager::hasEmbeddedKey(const QString& keyId) const {
    for (const auto& k : m_keys) {
        if (k.id == keyId) return true;
    }
    return false;
}

QList<EmbeddedKeyConfig> ConfigManager::embeddedKeys() const {
    return m_keys;
}

void ConfigManager::scrubAllKeySecrets() {
    for (auto& k : m_keys) {
        k.scrubSecrets();
    }
}

void ConfigManager::populateDefaultSamples() {
    m_folders.clear();
    m_sessions.clear();
    m_workspaces.clear();
    scrubAllKeySecrets();
    m_keys.clear();

    m_folders.append("Servers");
    m_folders.append("Network Devices");

    SessionConfig localSsh;
    localSsh.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    localSsh.name = "Localhost SSH";
    localSsh.folder = "Servers";
    localSsh.protocol = "SSH";
    localSsh.host = "127.0.0.1";
    localSsh.port = 22;
    localSsh.username = "";
    localSsh.authType = "interactive";
    localSsh.colorScheme = "NiceTerm Dark";

    SessionConfig demoEcho;
    demoEcho.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    demoEcho.name = "Demo Loopback Session";
    demoEcho.folder = "Servers";
    demoEcho.protocol = "Mock";
    demoEcho.host = "localhost";
    demoEcho.colorScheme = "TeraTerm Green";

    m_sessions.append(localSsh);
    m_sessions.append(demoEcho);
}

} // namespace NiceTerm
