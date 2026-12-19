#include "SshConfigParser.h"
#include "../core/AppConfig.h"
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryFile>

namespace NiceTerm {

namespace {

QString expandTildePath(QString path) {
    if (path == "~") {
        return QDir::homePath();
    }
    if (path.startsWith("~/") || path.startsWith("~\\")) {
        return QDir::homePath() + path.mid(1);
    }
    return path;
}

QStringList resolveIncludePattern(const QString& pattern, const QString& parentFilePath) {
    QString expanded = expandTildePath(pattern.trimmed());
    if (expanded.isEmpty()) return {};

    auto matchFiles = [](const QString& fullPattern) -> QStringList {
        QFileInfo fi(fullPattern);
        QString dirPath = fi.path();
        QString filePattern = fi.fileName();
        QDir dir(dirPath);
        if (!dir.exists()) return {};

        QStringList matched;
        const QFileInfoList entries = dir.entryInfoList(QStringList{filePattern}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo& entry : entries) {
            matched.append(entry.absoluteFilePath());
        }
        return matched;
    };

    if (QFileInfo(expanded).isAbsolute()) {
        return matchFiles(expanded);
    }

    // OpenSSH resolves relative Include patterns under ~/.ssh/ first, then relative to the parent config file
    QStringList sshDirMatches = matchFiles(QDir::homePath() + "/.ssh/" + expanded);
    if (!sshDirMatches.isEmpty()) {
        return sshDirMatches;
    }
    if (!parentFilePath.isEmpty()) {
        return matchFiles(QFileInfo(parentFilePath).absolutePath() + "/" + expanded);
    }
    return {};
}

QString expandIncludesRecursive(const QString& filePath, QSet<QString>& visited) {
    QFileInfo fi(filePath);
    QString canonical = fi.exists() ? fi.canonicalFilePath() : fi.absoluteFilePath();
    if (canonical.isEmpty() || visited.contains(canonical)) {
        return QString();
    }
    visited.insert(canonical);

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    QString content = QTextStream(&file).readAll();
    file.close();

    QStringList outLines;
    const QStringList lines = content.split('\n');
    static const QRegularExpression includeRegex("^include[\\s=]+(.*)$", QRegularExpression::CaseInsensitiveOption);

    for (const QString& rawLine : lines) {
        QString trimmed = rawLine.trimmed();
        auto match = includeRegex.match(trimmed);
        if (match.hasMatch()) {
            QString rest = match.captured(1).trimmed();
            const QStringList patterns = rest.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            for (QString pat : patterns) {
                if ((pat.startsWith('"') && pat.endsWith('"')) ||
                    (pat.startsWith('\'') && pat.endsWith('\''))) {
                    pat = pat.mid(1, pat.length() - 2);
                }
                const QStringList includedFiles = resolveIncludePattern(pat, filePath);
                for (const QString& inc : includedFiles) {
                    QString incContent = expandIncludesRecursive(inc, visited);
                    if (!incContent.isEmpty()) {
                        outLines.append(incContent);
                    }
                }
            }
        } else {
            outLines.append(rawLine);
        }
    }
    return outLines.join('\n');
}

bool runSshG(const QString& sshExe, const QString& configFilePath, const QString& hostAlias, QString& outText) {
    QProcess proc;
    QStringList args;
    args << "-G";
    if (!configFilePath.isEmpty()) {
        args << "-F" << configFilePath;
    }
    args << hostAlias;
    proc.start(sshExe, args);
    if (!proc.waitForStarted(2000)) {
        return false;
    }
    if (!proc.waitForFinished(3000)) {
        proc.kill();
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return false;
    }
    outText = QString::fromUtf8(proc.readAllStandardOutput());
    return !outText.isEmpty();
}

} // namespace

QString SshConfigParser::defaultSshConfigPath() {
    return QDir::homePath() + "/.ssh/config";
}

QString SshConfigParser::expandIncludes(const QString& filePath) {
    QSet<QString> visited;
    return expandIncludesRecursive(filePath, visited);
}

SshConfigEntry SshConfigParser::parseSshGOutput(const QString& hostAlias, const QString& sshGOutput) {
    SshConfigEntry entry;
    entry.hostPattern = hostAlias;

    QStringList candidateIdentities;
    const QStringList lines = sshGOutput.split('\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty()) continue;
        int spaceIdx = line.indexOf(' ');
        if (spaceIdx <= 0) continue;

        QString key = line.left(spaceIdx).trimmed().toLower();
        QString val = line.mid(spaceIdx + 1).trimmed();

        if (key == "hostname") {
            entry.hostName = val;
        } else if (key == "user") {
            entry.user = val;
        } else if (key == "port") {
            int p = val.toInt();
            if (p > 0) entry.port = p;
        } else if (key == "identityfile") {
            QString path = expandTildePath(val);
            if (!path.isEmpty() && !candidateIdentities.contains(path)) {
                candidateIdentities.append(path);
            }
        } else if (key == "proxyjump" && val.compare("none", Qt::CaseInsensitive) != 0) {
            entry.proxyJump = val;
        } else if (key == "proxycommand" && val.compare("none", Qt::CaseInsensitive) != 0) {
            entry.proxyCommand = val;
        } else if (key == "forwardagent") {
            entry.forwardAgent = (val.compare("yes", Qt::CaseInsensitive) == 0 || val.compare("true", Qt::CaseInsensitive) == 0);
        } else if (key == "compression") {
            entry.compression = (val.compare("yes", Qt::CaseInsensitive) == 0 || val.compare("true", Qt::CaseInsensitive) == 0);
        } else if (key == "serveraliveinterval") {
            entry.serverAliveInterval = val.toInt();
        } else if (key == "localforward") {
            QString norm = normalizeForwardSpec(val);
            if (!norm.isEmpty() && !entry.localForwards.contains(norm)) {
                entry.localForwards.append(norm);
                if (entry.localForward.isEmpty()) entry.localForward = norm;
            }
        } else if (key == "remoteforward") {
            QString norm = normalizeForwardSpec(val);
            if (!norm.isEmpty() && !entry.remoteForwards.contains(norm)) {
                entry.remoteForwards.append(norm);
                if (entry.remoteForward.isEmpty()) entry.remoteForward = norm;
            }
        } else if (key == "dynamicforward" && val.compare("none", Qt::CaseInsensitive) != 0) {
            entry.dynamicForward = val;
        } else if (key == "remotecommand" && val.compare("none", Qt::CaseInsensitive) != 0) {
            entry.remoteCommand = val;
        }
    }

    // ssh -G lists explicit IdentityFile entries first, followed by built-in defaults (~/.ssh/id_rsa, etc.).
    // Prefer the first existing key file so defaults that don't exist on disk don't mask a missing/password auth setup.
    for (const QString& idPath : candidateIdentities) {
        if (QFileInfo::exists(idPath)) {
            entry.identityFile = idPath;
            break;
        }
    }
    return entry;
}

QList<SshConfigEntry> SshConfigParser::parseFile(const QString& filePath) {
    QString expanded = expandIncludes(filePath);
    if (expanded.isEmpty()) {
        return {};
    }

    QList<SshConfigEntry> fallbackEntries = parseString(expanded);
    const QString sshExe = AppConfig::instance().resolveSshBinary();

    QTemporaryFile tempExpanded;
    QString sshGConfigPath = filePath;
    if (tempExpanded.open()) {
        tempExpanded.write(expanded.toUtf8());
        tempExpanded.flush();
        sshGConfigPath = tempExpanded.fileName();
    }

    QList<SshConfigEntry> resolvedEntries;
    for (const SshConfigEntry& fallback : fallbackEntries) {
        // Skip pure wildcard templates for ssh -G evaluation
        if (fallback.hostPattern.contains('*') || fallback.hostPattern.contains('?') || fallback.hostPattern.startsWith('!')) {
            resolvedEntries.append(fallback);
            continue;
        }

        QString sshGOut;
        if (!sshExe.isEmpty() && runSshG(sshExe, sshGConfigPath, fallback.hostPattern, sshGOut)) {
            SshConfigEntry resolved = parseSshGOutput(fallback.hostPattern, sshGOut);
            if (resolved.identityFile.isEmpty() && !fallback.identityFile.isEmpty()) {
                resolved.identityFile = fallback.identityFile;
            }
            if (resolved.customOptions.isEmpty() && !fallback.customOptions.isEmpty()) {
                resolved.customOptions = fallback.customOptions;
            }
            resolvedEntries.append(resolved);
        } else {
            resolvedEntries.append(fallback);
        }
    }
    return resolvedEntries;
}

QList<SshConfigEntry> SshConfigParser::parseString(const QString& content) {
    QList<SshConfigEntry> rawEntries;
    QStringList lines = content.split('\n');

    SshConfigEntry globalDefaults;
    SshConfigEntry* currentEntry = nullptr;

    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }

        static const QRegularExpression splitRegex("^([a-zA-Z0-9_]+)[\\s=]+(.*)$");
        auto match = splitRegex.match(line);
        if (!match.hasMatch()) {
            continue;
        }

        QString key = match.captured(1).trimmed().toLower();
        QString val = match.captured(2).trimmed();
        if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith('\'') && val.endsWith('\''))) {
            val = val.mid(1, val.length() - 2);
        }

        if (key == "host") {
            QStringList hosts = val.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            for (const QString& h : hosts) {
                if (h == "*") {
                    currentEntry = &globalDefaults;
                } else {
                    rawEntries.append(SshConfigEntry());
                    currentEntry = &rawEntries.last();
                    currentEntry->hostPattern = h;
                    currentEntry->port = globalDefaults.port;
                    currentEntry->user = globalDefaults.user;
                    currentEntry->identityFile = globalDefaults.identityFile;
                    currentEntry->proxyCommand = globalDefaults.proxyCommand;
                    currentEntry->proxyJump = globalDefaults.proxyJump;
                    currentEntry->forwardAgent = globalDefaults.forwardAgent;
                    currentEntry->compression = globalDefaults.compression;
                    currentEntry->serverAliveInterval = globalDefaults.serverAliveInterval;
                }
            }
            continue;
        }

        if (!currentEntry) {
            currentEntry = &globalDefaults;
        }

        if (key == "hostname") {
            currentEntry->hostName = val;
        } else if (key == "user") {
            currentEntry->user = val;
        } else if (key == "port") {
            currentEntry->port = val.toInt();
        } else if (key == "identityfile") {
            QString path = val;
            if (path.startsWith("~")) {
                path = QDir::homePath() + path.mid(1);
            }
            currentEntry->identityFile = path;
        } else if (key == "proxycommand") {
            currentEntry->proxyCommand = val;
        } else if (key == "proxyjump") {
            currentEntry->proxyJump = val;
        } else if (key == "forwardagent") {
            currentEntry->forwardAgent = (val.toLower() == "yes" || val.toLower() == "true");
        } else if (key == "compression") {
            currentEntry->compression = (val.toLower() == "yes" || val.toLower() == "true");
        } else if (key == "serveraliveinterval") {
            currentEntry->serverAliveInterval = val.toInt();
        } else if (key == "localforward") {
            QString norm = normalizeForwardSpec(val);
            if (!norm.isEmpty()) {
                currentEntry->localForwards.append(norm);
                currentEntry->localForward = norm;
            }
        } else if (key == "remoteforward") {
            QString norm = normalizeForwardSpec(val);
            if (!norm.isEmpty()) {
                currentEntry->remoteForwards.append(norm);
                currentEntry->remoteForward = norm;
            }
        } else if (key == "remotecommand") {
            currentEntry->remoteCommand = val;
        } else if (key == "dynamicforward") {
            currentEntry->dynamicForward = val;
        } else {
            currentEntry->customOptions.append(QString("%1=%2").arg(match.captured(1).trimmed(), val));
        }
    }

    // Wildcard resolution pass:
    // Separate pattern templates (e.g. "delldeb_*") and concrete hosts (e.g. "delldeb_d", "delldeb_l", "delldeb_cloud")
    QList<SshConfigEntry> templates;
    QList<SshConfigEntry> concreteEntries;

    for (const auto& entry : rawEntries) {
        if (entry.hostPattern.contains('*') || entry.hostPattern.contains('?')) {
            templates.append(entry);
        } else {
            concreteEntries.append(entry);
        }
    }

    // Apply template properties to matching concrete entries
    for (auto& concrete : concreteEntries) {
        for (const auto& tmpl : templates) {
            QRegularExpression rx(QRegularExpression::wildcardToRegularExpression(tmpl.hostPattern));
            if (rx.match(concrete.hostPattern).hasMatch()) {
                if (concrete.user.isEmpty() && !tmpl.user.isEmpty()) concrete.user = tmpl.user;
                if (concrete.identityFile.isEmpty() && !tmpl.identityFile.isEmpty()) concrete.identityFile = tmpl.identityFile;
                if ((concrete.port == 22 || concrete.port == 0) && tmpl.port > 0) concrete.port = tmpl.port;
                if (concrete.dynamicForward.isEmpty() && !tmpl.dynamicForward.isEmpty()) concrete.dynamicForward = tmpl.dynamicForward;
                if (concrete.proxyJump.isEmpty() && !tmpl.proxyJump.isEmpty()) concrete.proxyJump = tmpl.proxyJump;
                if (concrete.proxyCommand.isEmpty() && !tmpl.proxyCommand.isEmpty()) concrete.proxyCommand = tmpl.proxyCommand;
                if (concrete.remoteCommand.isEmpty() && !tmpl.remoteCommand.isEmpty()) concrete.remoteCommand = tmpl.remoteCommand;
                if (!concrete.forwardAgent && tmpl.forwardAgent) concrete.forwardAgent = true;
                if (!concrete.compression && tmpl.compression) concrete.compression = true;

                // Merge port forwards
                for (const auto& lf : tmpl.localForwards) {
                    QString norm = normalizeForwardSpec(lf);
                    if (!concrete.localForwards.contains(norm)) {
                        concrete.localForwards.append(norm);
                    }
                }
                for (const auto& rf : tmpl.remoteForwards) {
                    QString norm = normalizeForwardSpec(rf);
                    if (!concrete.remoteForwards.contains(norm)) {
                        concrete.remoteForwards.append(norm);
                    }
                }
                for (const auto& opt : tmpl.customOptions) {
                    if (!concrete.customOptions.contains(opt)) {
                        concrete.customOptions.append(opt);
                    }
                }
            }
        }
    }

    // Apply Host * globalDefaults (including when Host * appears after Include or concrete hosts)
    for (auto& concrete : concreteEntries) {
        if (concrete.user.isEmpty() && !globalDefaults.user.isEmpty()) concrete.user = globalDefaults.user;
        if (concrete.identityFile.isEmpty() && !globalDefaults.identityFile.isEmpty()) concrete.identityFile = globalDefaults.identityFile;
        if ((concrete.port == 22 || concrete.port == 0) && globalDefaults.port > 0) concrete.port = globalDefaults.port;
        if (concrete.serverAliveInterval == 60 && globalDefaults.serverAliveInterval != 60) {
            concrete.serverAliveInterval = globalDefaults.serverAliveInterval;
        }
        if (concrete.dynamicForward.isEmpty() && !globalDefaults.dynamicForward.isEmpty()) concrete.dynamicForward = globalDefaults.dynamicForward;
        if (concrete.proxyJump.isEmpty() && !globalDefaults.proxyJump.isEmpty()) concrete.proxyJump = globalDefaults.proxyJump;
        if (concrete.proxyCommand.isEmpty() && !globalDefaults.proxyCommand.isEmpty()) concrete.proxyCommand = globalDefaults.proxyCommand;
        if (concrete.remoteCommand.isEmpty() && !globalDefaults.remoteCommand.isEmpty()) concrete.remoteCommand = globalDefaults.remoteCommand;
        if (!concrete.forwardAgent && globalDefaults.forwardAgent) concrete.forwardAgent = true;
        if (!concrete.compression && globalDefaults.compression) concrete.compression = true;
        for (const auto& opt : globalDefaults.customOptions) {
            if (!concrete.customOptions.contains(opt)) concrete.customOptions.append(opt);
        }
    }

    // If there were only templates and no concrete hosts, return the templates so they are not lost
    if (concreteEntries.isEmpty() && !templates.isEmpty()) {
        return templates;
    }

    return concreteEntries;
}

SessionConfig SshConfigParser::entryToSessionConfig(const SshConfigEntry& entry, const QString& targetFolder) {
    SessionConfig cfg;
    cfg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    cfg.name = entry.hostPattern;
    cfg.folder = targetFolder;
    cfg.protocol = "SSH";

    cfg.host = entry.hostName.isEmpty() ? entry.hostPattern : entry.hostName;
    cfg.username = entry.user;
    cfg.port = entry.port > 0 ? entry.port : 22;
    cfg.keyPath = entry.identityFile;
    cfg.authType = entry.identityFile.isEmpty() ? "interactive" : "key";

    if (!entry.proxyJump.isEmpty()) {
        cfg.proxyType = "ProxyJump";
        cfg.proxyJump = entry.proxyJump;
    } else if (!entry.proxyCommand.isEmpty()) {
        cfg.proxyType = "ProxyCommand";
        cfg.proxyCommand = entry.proxyCommand;
    } else {
        cfg.proxyType = "None";
    }

    cfg.forwardAgent = entry.forwardAgent;
    cfg.compression = entry.compression;
    cfg.initialCommand = entry.remoteCommand;
    cfg.keepaliveInterval = entry.serverAliveInterval;
    cfg.localForward = entry.localForwards.join(", ");
    cfg.localForwards = entry.localForwards;
    cfg.remoteForward = entry.remoteForwards.join(", ");
    cfg.remoteForwards = entry.remoteForwards;
    cfg.dynamicForward = entry.dynamicForward;
    cfg.extraOptions = entry.customOptions;

    return cfg;
}

QString SshConfigParser::normalizeForwardSpec(const QString& raw) {
    QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return QString();

    if ((trimmed.startsWith('"') && trimmed.endsWith('"')) ||
        (trimmed.startsWith('\'') && trimmed.endsWith('\''))) {
        trimmed = trimmed.mid(1, trimmed.length() - 2).trimmed();
    }

    // Convert whitespace separator between local spec and target spec to colon:
    // e.g. "8096 localhost:8096" -> "8096:localhost:8096"
    // e.g. "127.0.0.1:8096 localhost:8096" -> "127.0.0.1:8096:localhost:8096"
    QStringList parts = trimmed.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (parts.size() >= 2) {
        return parts.join(':');
    }
    return trimmed;
}

QStringList SshConfigParser::parseForwardList(const QString& text) {
    QStringList result;
    // Split by comma, semicolon, newline
    QStringList tokens = text.split(QRegularExpression("[\r\n,;]+"), Qt::SkipEmptyParts);
    for (const QString& t : tokens) {
        QString norm = normalizeForwardSpec(t);
        if (!norm.isEmpty() && !result.contains(norm)) {
            result.append(norm);
        }
    }
    return result;
}

} // namespace NiceTerm
