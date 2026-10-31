#include "ConfigManager.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>

namespace NiceTerm {

ConfigManager::ConfigManager(QObject* parent) : QObject(parent) {
    m_currentFilePath = defaultStoragePath();
}

ConfigManager& ConfigManager::instance() {
    static ConfigManager inst;
    return inst;
}

QString ConfigManager::defaultStoragePath() const {
    QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!configDir.isEmpty()) {
        QFileInfo fi(configDir);
        // Check if writable or parent writable
        QDir parentDir = fi.dir();
        if (parentDir.exists() && QFileInfo(parentDir.absolutePath()).isWritable()) {
            return configDir + "/sessions.json";
        }
    }

    // Fallback for portable / sandboxed mode
    QString localDir = QDir::currentPath() + "/.niceterm";
    if (QFileInfo(QDir::currentPath()).isWritable()) {
        return localDir + "/sessions.json";
    }

    // Ultimate fallback
    return QDir::tempPath() + "/niceterm/sessions.json";
}

bool ConfigManager::load(const QString& filePath) {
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

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Failed to parse JSON config:" << parseError.errorString();
        return false;
    }

    QJsonObject root = doc.object();
    m_sessions.clear();
    m_folders.clear();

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

    emit configLoaded();
    return true;
}

bool ConfigManager::save(const QString& filePath) {
    QString targetPath = filePath.isEmpty() ? m_currentFilePath : filePath;
    QFileInfo fileInfo(targetPath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        QDir().mkpath(dir.absolutePath());
    }

    QJsonObject root;
    root["formatVersion"] = 2;
    root["encrypted"] = true;
    QJsonArray foldersArray;
    for (const auto& f : m_folders) {
        foldersArray.append(f);
    }
    root["folders"] = foldersArray;

    QJsonArray sessionsArray;
    for (const auto& s : m_sessions) {
        sessionsArray.append(s.toJson());
    }
    root["sessions"] = sessionsArray;

    QJsonDocument doc(root);
    QString tempPath = targetPath + ".tmp";
    QFile tempFile(tempPath);
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Failed to open temp config file for writing:" << tempPath;
        return false;
    }

    tempFile.write(doc.toJson(QJsonDocument::Indented));
    tempFile.close();

    // Atomic replace
    if (QFile::exists(targetPath)) {
        QFile::remove(targetPath);
    }
    return tempFile.rename(targetPath);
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
    if (!clean.isEmpty() && !m_folders.contains(clean)) {
        m_folders.append(clean);
        save();
        emit folderAdded(clean);
    }
}

void ConfigManager::removeFolder(const QString& folderPath) {
    if (m_folders.removeOne(folderPath)) {
        save();
        emit folderRemoved(folderPath);
    }
}

QStringList ConfigManager::folders() const {
    return m_folders;
}

void ConfigManager::populateDefaultSamples() {
    m_folders.clear();
    m_sessions.clear();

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
