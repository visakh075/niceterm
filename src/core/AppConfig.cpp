#include "AppConfig.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>

namespace NiceTerm {

AppConfig::AppConfig(QObject* parent) : QObject(parent) {
    initDefaults();
}

AppConfig& AppConfig::instance() {
    static AppConfig inst;
    return inst;
}

QString AppConfig::portableDirectory() {
    const QString envDir = qEnvironmentVariable("NICETERM_PORTABLE_DIR").trimmed();
    if (!envDir.isEmpty()) {
        return QDir::cleanPath(envDir);
    }

    auto hasPortableMarker = [](const QString& dir) -> bool {
        if (dir.isEmpty()) return false;
        static const char* const kMarkers[] = {
            "portable",
            ".portable",
            "niceterm.portable",
            "app_config.json",
            "sessions.json",
            "theme.json"
        };
        for (const char* marker : kMarkers) {
            if (QFileInfo::exists(dir + "/" + QLatin1String(marker))) {
                return true;
            }
        }
        return false;
    };

    const QString appImagePath = qEnvironmentVariable("APPIMAGE").trimmed();
    if (!appImagePath.isEmpty()) {
        const QString appImageDir = QDir::cleanPath(QFileInfo(appImagePath).absolutePath());
        if (hasPortableMarker(appImageDir)) {
            return appImageDir;
        }
    }

    if (!QCoreApplication::instance()) {
        return QString();
    }
    const QString appDir = QDir::cleanPath(QCoreApplication::applicationDirPath());
    if (hasPortableMarker(appDir)) {
        return appDir;
    }
    return QString();
}

bool AppConfig::isPortableMode() {
    return !portableDirectory().isEmpty();
}

QString AppConfig::defaultDirectory() {
    QString portableDir = portableDirectory();
    if (!portableDir.isEmpty()) {
        QDir().mkpath(portableDir);
        return portableDir;
    }
    QString dir = QDir::homePath() + "/.niceterm";
    if (!QDir().mkpath(dir)) {
        QString xdg = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (!xdg.isEmpty() && QDir().mkpath(xdg)) {
            return xdg;
        }
        QString tmp = QDir::tempPath() + "/niceterm";
        QDir().mkpath(tmp);
        return tmp;
    }
    return dir;
}

QString AppConfig::defaultAppConfigPath() {
    return defaultDirectory() + "/app_config.json";
}

QString AppConfig::defaultSessionsPath() {
    return defaultDirectory() + "/sessions.json";
}

QString AppConfig::defaultLogsDirectory() {
    QString logs = defaultDirectory() + "/logs";
    QDir().mkpath(logs);
    return logs;
}

void AppConfig::initDefaults() {
    theme = "NiceTerm Dark";
    font.guiFontFamily = "-apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Helvetica, Arial, sans-serif";
    font.guiFontSize = "12px";
    font.terminalFontFamily = "Monospace";
    font.terminalFontSize = 11;
    sessionConfigPath = defaultSessionsPath();
    logging.defaultLogDirectory = defaultLogsDirectory();
    logging.defaultLogMode = "Plain";
    logging.defaultLogFileNamePattern = "%Y%M%D_%h%m%s_%n.log";
    logging.timestampFormat = "[yyyy-MM-dd hh:mm:ss] ";
    logging.autoLog = false;
    logging.logAppend = true;
    sshBinaryMode = "System";
    customSshPath = "";
    currentFilePath = defaultAppConfigPath();
}

bool AppConfig::load(const QString& filePath) {
    QString targetPath = filePath.trimmed().isEmpty() ? defaultAppConfigPath() : filePath.trimmed();
    currentFilePath = targetPath;

    QFile file(targetPath);
    if (!file.exists()) {
        initDefaults();

        // Check if legacy sessions.json exists in ~/.config/niceterm/ (skip in portable mode)
        if (!isPortableMode()) {
            QString legacyDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
            QString legacySessions = legacyDir + "/sessions.json";
            if (QFile::exists(legacySessions) && !QFile::exists(sessionConfigPath)) {
                QFile::copy(legacySessions, sessionConfigPath);
            }
        }

        save(targetPath);
        emit configChanged();
        return true;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Failed to open app_config.json for reading:" << targetPath;
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Failed to parse app_config.json:" << err.errorString();
        return false;
    }

    QJsonObject root = doc.object();

    if (root.contains("theme") && root["theme"].isString()) {
        theme = root["theme"].toString();
    }

    if (root.contains("sshBinaryMode") && root["sshBinaryMode"].isString()) {
        sshBinaryMode = root["sshBinaryMode"].toString();
    }
    if (root.contains("customSshPath") && root["customSshPath"].isString()) {
        customSshPath = root["customSshPath"].toString();
    }

    const QString baseDir = QFileInfo(targetPath).absolutePath();
    auto resolveConfigPath = [&](QString p) -> QString {
        p = p.trimmed();
        if (p.startsWith("~/")) {
            p = QDir::homePath() + p.mid(1);
        } else if (!p.isEmpty() && QFileInfo(p).isRelative()) {
            p = QDir::cleanPath(baseDir + "/" + p);
        }
        return p;
    };

    if (root.contains("sessionConfigPath") && root["sessionConfigPath"].isString()) {
        QString sPath = resolveConfigPath(root["sessionConfigPath"].toString());
        if (!sPath.isEmpty()) {
            sessionConfigPath = sPath;
        }
    }

    if (root.contains("font") && root["font"].isObject()) {
        QJsonObject fObj = root["font"].toObject();
        if (fObj.contains("guiFontFamily")) font.guiFontFamily = fObj["guiFontFamily"].toString();
        if (fObj.contains("guiFontSize")) font.guiFontSize = fObj["guiFontSize"].toString();
        if (fObj.contains("terminalFontFamily")) font.terminalFontFamily = fObj["terminalFontFamily"].toString();
        if (fObj.contains("terminalFontSize")) font.terminalFontSize = fObj["terminalFontSize"].toInt(11);
    }

    if (root.contains("logging") && root["logging"].isObject()) {
        QJsonObject lObj = root["logging"].toObject();
        if (lObj.contains("defaultLogDirectory")) {
            QString lDir = resolveConfigPath(lObj["defaultLogDirectory"].toString());
            if (!lDir.isEmpty()) {
                logging.defaultLogDirectory = lDir;
            }
        }
        if (lObj.contains("defaultLogMode")) logging.defaultLogMode = lObj["defaultLogMode"].toString();
        if (lObj.contains("defaultLogFileNamePattern")) logging.defaultLogFileNamePattern = lObj["defaultLogFileNamePattern"].toString();
        if (lObj.contains("timestampFormat")) logging.timestampFormat = lObj["timestampFormat"].toString();
        if (lObj.contains("autoLog")) logging.autoLog = lObj["autoLog"].toBool(false);
        if (lObj.contains("logAppend")) logging.logAppend = lObj["logAppend"].toBool(true);
    }

    emit configChanged();
    return true;
}

bool AppConfig::save(const QString& filePath) {
    QString targetPath = filePath.trimmed().isEmpty() ? currentFilePath : filePath.trimmed();
    if (targetPath.isEmpty()) {
        targetPath = defaultAppConfigPath();
    }
    currentFilePath = targetPath;

    QFileInfo fi(targetPath);
    QDir().mkpath(fi.dir().absolutePath());

    QJsonObject root;
    root["theme"] = theme;
    root["sessionConfigPath"] = sessionConfigPath;
    root["sshBinaryMode"] = sshBinaryMode;
    root["customSshPath"] = customSshPath;

    QJsonObject fObj;
    fObj["guiFontFamily"] = font.guiFontFamily;
    fObj["guiFontSize"] = font.guiFontSize;
    fObj["terminalFontFamily"] = font.terminalFontFamily;
    fObj["terminalFontSize"] = font.terminalFontSize;
    root["font"] = fObj;

    QJsonObject lObj;
    lObj["defaultLogDirectory"] = logging.defaultLogDirectory;
    lObj["defaultLogMode"] = logging.defaultLogMode;
    lObj["defaultLogFileNamePattern"] = logging.defaultLogFileNamePattern;
    lObj["timestampFormat"] = logging.timestampFormat;
    lObj["autoLog"] = logging.autoLog;
    lObj["logAppend"] = logging.logAppend;
    root["logging"] = lObj;

    QJsonDocument doc(root);
    QFile file(targetPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Failed to open app_config.json for writing:" << targetPath;
        return false;
    }

    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    emit configChanged();
    return true;
}

QString AppConfig::resolveLogDirectory(const QString& sessionDir) const {
    if (!sessionDir.trimmed().isEmpty()) {
        return sessionDir.trimmed();
    }
    if (!logging.defaultLogDirectory.trimmed().isEmpty()) {
        return logging.defaultLogDirectory.trimmed();
    }
    return defaultLogsDirectory();
}

QString AppConfig::resolveLogMode(const QString& sessionMode) const {
    if (!sessionMode.trimmed().isEmpty()) {
        return sessionMode.trimmed();
    }
    if (!logging.defaultLogMode.trimmed().isEmpty()) {
        return logging.defaultLogMode.trimmed();
    }
    return "Plain";
}

QString AppConfig::resolveLogFileNamePattern(const QString& sessionPattern) const {
    if (!sessionPattern.trimmed().isEmpty()) {
        return sessionPattern.trimmed();
    }
    if (!logging.defaultLogFileNamePattern.trimmed().isEmpty()) {
        return logging.defaultLogFileNamePattern.trimmed();
    }
    return "%Y%M%D_%h%m%s_%n.log";
}

bool AppConfig::resolveAutoLog(bool sessionAutoLog) const {
    return sessionAutoLog || logging.autoLog;
}

bool AppConfig::resolveLogAppend(bool sessionLogAppend) const {
    return sessionLogAppend;
}

QString AppConfig::detectSystemSsh() {
#ifdef Q_OS_WIN
    QString progFilesSsh = "C:\\Program Files\\OpenSSH\\ssh.exe";
    if (QFileInfo::exists(progFilesSsh)) {
        return progFilesSsh;
    }
    QString winSsh = "C:\\Windows\\System32\\OpenSSH\\ssh.exe";
    if (QFileInfo::exists(winSsh)) {
        return winSsh;
    }
#else
    if (QFileInfo::exists("/usr/bin/ssh")) {
        return "/usr/bin/ssh";
    }
#endif
    QString found = QStandardPaths::findExecutable("ssh");
    if (!found.isEmpty()) {
        return found;
    }
    return "ssh";
}

QString AppConfig::detectBundledSsh() {
    QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    if (QFileInfo::exists(appDir + "/ssh/ssh.exe")) {
        return appDir + "/ssh/ssh.exe";
    }
    if (QFileInfo::exists(appDir + "/ssh.exe")) {
        return appDir + "/ssh.exe";
    }
#else
    if (QFileInfo::exists(appDir + "/ssh/ssh")) {
        return appDir + "/ssh/ssh";
    }
    if (QFileInfo::exists(appDir + "/ssh")) {
        return appDir + "/ssh";
    }
#endif
    return QString();
}

QString AppConfig::resolveSshBinary(const QString& sessionOverride) const {
    // 1. Session-level explicit override takes highest precedence if provided
    if (!sessionOverride.trimmed().isEmpty()) {
        return sessionOverride.trimmed();
    }

    // 2. Custom binary specified in App Preferences
    if (sshBinaryMode == "Custom" && !customSshPath.trimmed().isEmpty()) {
        return customSshPath.trimmed();
    }

    // 3. User explicitly selected "Bundled"
    if (sshBinaryMode == "Bundled") {
        QString bundled = detectBundledSsh();
        if (!bundled.isEmpty()) {
            return bundled;
        }
    }

    // 4. Default / "System" mode: System OpenSSH has 1st priority!
    QString sysSsh = detectSystemSsh();
    if (!sysSsh.isEmpty()) {
        return sysSsh;
    }

    // Fall back to bundled if system is not found
    QString bundled = detectBundledSsh();
    if (!bundled.isEmpty()) {
        return bundled;
    }

    return "ssh";
}

QString AppConfig::detectSystemSftp() {
#ifdef Q_OS_WIN
    QString winSftp = "C:\\Windows\\System32\\OpenSSH\\sftp.exe";
    if (QFileInfo::exists(winSftp)) {
        return winSftp;
    }
#else
    if (QFileInfo::exists("/usr/bin/sftp")) {
        return "/usr/bin/sftp";
    }
#endif
    QString found = QStandardPaths::findExecutable("sftp");
    if (!found.isEmpty()) {
        return found;
    }
    return "sftp";
}

QString AppConfig::detectBundledSftp() {
    QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    if (QFileInfo::exists(appDir + "/ssh/sftp.exe")) {
        return appDir + "/ssh/sftp.exe";
    }
    if (QFileInfo::exists(appDir + "/sftp.exe")) {
        return appDir + "/sftp.exe";
    }
#else
    if (QFileInfo::exists(appDir + "/ssh/sftp")) {
        return appDir + "/ssh/sftp";
    }
    if (QFileInfo::exists(appDir + "/sftp")) {
        return appDir + "/sftp";
    }
#endif
    return QString();
}

QString AppConfig::resolveSftpBinary(const QString& sessionOverride) const {
    if (!sessionOverride.trimmed().isEmpty()) {
        QString over = sessionOverride.trimmed();
        if (over.endsWith("ssh.exe", Qt::CaseInsensitive)) {
            over.replace(over.length() - 7, 7, "sftp.exe");
        } else if (over.endsWith("ssh", Qt::CaseInsensitive)) {
            over.replace(over.length() - 3, 3, "sftp");
        }
        return over;
    }

    if (sshBinaryMode == "Custom" && !customSshPath.trimmed().isEmpty()) {
        QString custom = customSshPath.trimmed();
        if (custom.endsWith("ssh.exe", Qt::CaseInsensitive)) {
            custom.replace(custom.length() - 7, 7, "sftp.exe");
            return custom;
        } else if (custom.endsWith("ssh", Qt::CaseInsensitive)) {
            custom.replace(custom.length() - 3, 3, "sftp");
            return custom;
        }
        return custom;
    }

    if (sshBinaryMode == "Bundled") {
        QString bundled = detectBundledSftp();
        if (!bundled.isEmpty()) {
            return bundled;
        }
    }

    QString sysSftp = detectSystemSftp();
    if (!sysSftp.isEmpty()) {
        return sysSftp;
    }

    QString bundled = detectBundledSftp();
    if (!bundled.isEmpty()) {
        return bundled;
    }

    return "sftp";
}

QString AppConfig::detectAskpass() {
    QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    const QString name = "niceterm-askpass.exe";
#else
    const QString name = "niceterm-askpass";
#endif

    // 1. Next to the main executable
    QString path = appDir + "/" + name;
    if (QFileInfo::exists(path)) {
        return QDir::toNativeSeparators(QFileInfo(path).canonicalFilePath());
    }

    // 2. In ../bin (FHS or staged layout)
    path = appDir + "/../bin/" + name;
    if (QFileInfo::exists(path)) {
        return QDir::toNativeSeparators(QFileInfo(path).canonicalFilePath());
    }

    // 3. In ./bin
    path = appDir + "/bin/" + name;
    if (QFileInfo::exists(path)) {
        return QDir::toNativeSeparators(QFileInfo(path).canonicalFilePath());
    }

    // 4. In build/development trees
    QString cwd = QDir::currentPath();
    QStringList candidates = {
        cwd + "/" + name,
        cwd + "/build/" + name,
        cwd + "/build/linux-make-release/" + name,
        cwd + "/build-win/" + name,
        cwd + "/dist/" + name,
        cwd + "/build/linux-make-release/stage/bin/" + name
    };
    for (const auto& c : candidates) {
        if (QFileInfo::exists(c)) {
            return QDir::toNativeSeparators(QFileInfo(c).canonicalFilePath());
        }
    }

    // 5. Look in PATH
    QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty()) {
        return QDir::toNativeSeparators(found);
    }

    return QString();
}

QString AppConfig::resolveAskpassBinary(const QString& sessionOverride) const {
    if (!sessionOverride.trimmed().isEmpty()) {
        return sessionOverride.trimmed();
    }
    return detectAskpass();
}

void AppConfig::appendPortableToolsToPath(QProcessEnvironment& env) {
    QStringList extraDirs;
    auto addDir = [&](const QString& d) {
        if (d.isEmpty()) return;
        QString native = QDir::toNativeSeparators(QDir::cleanPath(d));
        if (!extraDirs.contains(native) && QFileInfo::exists(native)) {
            extraDirs.append(native);
        }
    };

    const QString pDir = portableDirectory();
    if (!pDir.isEmpty()) {
        addDir(pDir);
        addDir(pDir + "/bin");
    }
    if (QCoreApplication::instance()) {
        const QString appDir = QCoreApplication::applicationDirPath();
        addDir(appDir);
        addDir(appDir + "/bin");
    }
    if (extraDirs.isEmpty()) return;

    const QChar sep = QDir::listSeparator();
    const QString key = env.contains("PATH") ? QStringLiteral("PATH")
                      : (env.contains("Path") ? QStringLiteral("Path") : QStringLiteral("PATH"));
    QString cur = env.value(key);
    for (const QString& dir : extraDirs) {
        if (!cur.split(sep, Qt::SkipEmptyParts).contains(dir, Qt::CaseInsensitive)) {
            if (!cur.isEmpty() && !cur.endsWith(sep)) {
                cur.append(sep);
            }
            cur.append(dir);
        }
    }
    env.insert(key, cur);
}

} // namespace NiceTerm
