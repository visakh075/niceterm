#include "SshConfigParser.h"
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace NiceTerm {

QString SshConfigParser::defaultSshConfigPath() {
    return QDir::homePath() + "/.ssh/config";
}

QList<SshConfigEntry> SshConfigParser::parseFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    QTextStream in(&file);
    QString content = in.readAll();
    file.close();
    return parseString(content);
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
