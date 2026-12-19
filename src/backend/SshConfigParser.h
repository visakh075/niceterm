#ifndef NICETERM_SSHCONFIGPARSER_H
#define NICETERM_SSHCONFIGPARSER_H

#include "../core/SessionConfig.h"
#include <QString>
#include <QList>

namespace NiceTerm {

struct SshConfigEntry {
    QString hostPattern;
    QString hostName;
    QString user;
    int port = 22;
    QString identityFile;
    QString proxyCommand;
    QString proxyJump;
    bool forwardAgent = false;
    bool compression = false;
    int serverAliveInterval = 60;
    QString localForward;
    QStringList localForwards;
    QString remoteForward;
    QStringList remoteForwards;
    QString remoteCommand;
    QString dynamicForward;
    QStringList customOptions;
};

class SshConfigParser {
public:
    static QString defaultSshConfigPath();
    static QList<SshConfigEntry> parseFile(const QString& filePath);
    static QList<SshConfigEntry> parseString(const QString& content);
    static QString expandIncludes(const QString& filePath);
    static SshConfigEntry parseSshGOutput(const QString& hostAlias, const QString& sshGOutput);
    static SessionConfig entryToSessionConfig(const SshConfigEntry& entry, const QString& targetFolder = "SSH Config");
    static QString normalizeForwardSpec(const QString& raw);
    static QStringList parseForwardList(const QString& text);
};

} // namespace NiceTerm

#endif // NICETERM_SSHCONFIGPARSER_H

