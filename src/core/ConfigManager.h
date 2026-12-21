#ifndef NICETERM_CONFIGMANAGER_H
#define NICETERM_CONFIGMANAGER_H

#include "SessionConfig.h"
#include "WorkspaceConfig.h"
#include "EmbeddedKeyConfig.h"
#include <QObject>
#include <QList>
#include <QStringList>

namespace NiceTerm {

class ConfigManager : public QObject {
    Q_OBJECT
public:
    explicit ConfigManager(QObject* parent = nullptr);
    static ConfigManager& instance();

    bool isFileEncrypted(const QString& filePath = QString()) const;
    bool load(const QString& filePath = QString(), const QString& passphrase = QString());
    bool save(const QString& filePath = QString(), const QString& passphrase = QString());

    bool createNewSessionFile(const QString& filePath, const QString& passphrase = QString());

    void setFilePassphrase(const QString& passphrase);
    QString filePassphrase() const;
    bool hasFilePassphrase() const;
    void clearFilePassphrase();

    bool isFileLocked() const;
    void setFileLocked(bool locked);

    QString currentFilePath() const;
    void setCurrentFilePath(const QString& path);

    // Sessions
    void addSession(const SessionConfig& session);
    void updateSession(const SessionConfig& session);
    void addOrUpdateSession(const SessionConfig& session);
    bool updateSessionPort(const QString& sessionId, const QString& newPortName);
    void removeSession(const QString& sessionId);
    bool renameSession(const QString& sessionId, const QString& newName);
    bool moveSession(const QString& sessionId, const QString& targetFolder);
    bool moveSessionTo(const QString& sessionId, const QString& targetFolder,
                       const QString& anchorSessionId = QString(), bool insertBefore = false);
    bool moveSessionStep(const QString& sessionId, int direction);
    SessionConfig getSession(const QString& sessionId) const;
    bool hasSession(const QString& sessionId) const;
    QList<SessionConfig> sessions() const;
    QList<SessionConfig> sessionsInFolder(const QString& folder) const;

    // Folders
    void addFolder(const QString& folderPath);
    void removeFolder(const QString& folderPath);
    bool renameFolder(const QString& oldFolderPath, const QString& newFolderPath);
    bool moveFolderTo(const QString& folderPath, const QString& targetParentFolder,
                      const QString& anchorFolderPath = QString(), bool insertBefore = false);
    bool moveFolderStep(const QString& folderPath, int direction);
    QStringList siblingFolders(const QString& folderPath) const;
    QStringList folders() const;

    QString defaultStoragePath() const;

    // Workspaces
    void addOrUpdateWorkspace(const WorkspaceConfig& workspace);
    void removeWorkspace(const QString& workspaceId);
    WorkspaceConfig getWorkspace(const QString& workspaceId) const;
    bool hasWorkspace(const QString& workspaceId) const;
    QList<WorkspaceConfig> workspaces() const;

    // Embedded Key Vault (persisted only when session file is encrypted)
    void addOrUpdateEmbeddedKey(const EmbeddedKeyConfig& key);
    void removeEmbeddedKey(const QString& keyId);
    EmbeddedKeyConfig getEmbeddedKey(const QString& keyId) const;
    bool hasEmbeddedKey(const QString& keyId) const;
    QList<EmbeddedKeyConfig> embeddedKeys() const;
    void scrubAllKeySecrets();

signals:
    void sessionAdded(const SessionConfig& session);
    void sessionUpdated(const SessionConfig& session);
    void sessionRemoved(const QString& sessionId);
    void sessionsReordered();
    void folderAdded(const QString& folderPath);
    void folderRemoved(const QString& folderPath);
    void folderRenamed(const QString& oldFolderPath, const QString& newFolderPath);
    void foldersReordered();
    void workspacesChanged();
    void embeddedKeysChanged();
    void configLoaded();

private:
    void populateDefaultSamples();
    QList<SessionConfig> m_sessions;
    QStringList m_folders;
    QList<WorkspaceConfig> m_workspaces;
    QList<EmbeddedKeyConfig> m_keys;
    QString m_currentFilePath;
    QString m_filePassphrase;
    bool m_isLocked = false;
};

} // namespace NiceTerm

#endif // NICETERM_CONFIGMANAGER_H

