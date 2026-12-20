#ifndef NICETERM_APPCONFIG_H
#define NICETERM_APPCONFIG_H

#include <QString>
#include <QObject>
#include <QDir>
#include <QProcessEnvironment>

namespace NiceTerm {

struct LoggingConfig {
    QString defaultLogDirectory;
    QString defaultLogMode = "Plain"; // "Plain", "Raw", "Timestamped"
    QString defaultLogFileNamePattern = "%Y%M%D_%h%m%s_%n.log";
    QString timestampFormat = "[yyyy-MM-dd hh:mm:ss] ";
    bool autoLog = false;
    bool logAppend = true;
};

struct FontConfig {
    QString guiFontFamily;
    QString guiFontSize;
    QString terminalFontFamily = "Monospace";
    int terminalFontSize = 11;
};

class AppConfig : public QObject {
    Q_OBJECT
public:
    explicit AppConfig(QObject* parent = nullptr);
    static AppConfig& instance();

    static bool isPortableMode();
    static QString portableDirectory();
    static QString defaultDirectory();
    static QString defaultAppConfigPath();
    static QString defaultSessionsPath();
    static QString defaultLogsDirectory();

    bool load(const QString& filePath = QString());
    bool save(const QString& filePath = QString());

    // Settings
    QString theme = "NiceTerm Dark";
    FontConfig font;
    QString sessionConfigPath;
    LoggingConfig logging;
    QString currentFilePath;

    // SSH Client settings
    QString sshBinaryMode = "System"; // "System" (default), "Bundled", "Custom"
    QString customSshPath;

    // Detection & resolution helpers (First priority to system)
    static QString detectSystemSsh();
    static QString detectBundledSsh();
    QString resolveSshBinary(const QString& sessionOverride = QString()) const;

    static QString detectSystemSftp();
    static QString detectBundledSftp();
    QString resolveSftpBinary(const QString& sessionOverride = QString()) const;

    static QString detectAskpass();
    QString resolveAskpassBinary(const QString& sessionOverride = QString()) const;
    static void appendPortableToolsToPath(QProcessEnvironment& env);

    // Priority resolution helpers: session-specific configs take precedence if set
    QString resolveLogDirectory(const QString& sessionDir = QString()) const;
    QString resolveLogMode(const QString& sessionMode = QString()) const;
    QString resolveLogFileNamePattern(const QString& sessionPattern = QString()) const;
    bool resolveAutoLog(bool sessionAutoLog) const;
    bool resolveLogAppend(bool sessionLogAppend) const;

signals:
    void configChanged();

private:
    void initDefaults();
};

} // namespace NiceTerm

#endif // NICETERM_APPCONFIG_H

