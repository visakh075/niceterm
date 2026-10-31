#ifndef NICETERM_CONFIGMANAGER_H
#define NICETERM_CONFIGMANAGER_H

#include "SessionConfig.h"
#include <QObject>
#include <QList>
#include <QStringList>

namespace NiceTerm {

class ConfigManager : public QObject {
    Q_OBJECT
public:
    explicit ConfigManager(QObject* parent = nullptr);
    static ConfigManager& instance();

    bool load(const QString& filePath = QString());
    bool save(const QString& filePath = QString());

    // Sessions
    void addSession(const SessionConfig& session);
    void updateSession(const SessionConfig& session);
    void addOrUpdateSession(const SessionConfig& session);
    void removeSession(const QString& sessionId);
    SessionConfig getSession(const QString& sessionId) const;
    bool hasSession(const QString& sessionId) const;
    QList<SessionConfig> sessions() const;
    QList<SessionConfig> sessionsInFolder(const QString& folder) const;

    // Folders
    void addFolder(const QString& folderPath);
    void removeFolder(const QString& folderPath);
    QStringList folders() const;

    QString defaultStoragePath() const;

signals:
    void sessionAdded(const SessionConfig& session);
    void sessionUpdated(const SessionConfig& session);
    void sessionRemoved(const QString& sessionId);
    void folderAdded(const QString& folderPath);
    void folderRemoved(const QString& folderPath);
    void configLoaded();

private:
    void populateDefaultSamples();
    QList<SessionConfig> m_sessions;
    QStringList m_folders;
    QString m_currentFilePath;
};

} // namespace NiceTerm

#endif // NICETERM_CONFIGMANAGER_H

