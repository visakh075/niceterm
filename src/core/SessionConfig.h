#ifndef NICETERM_SESSIONCONFIG_H
#define NICETERM_SESSIONCONFIG_H

#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>

namespace NiceTerm {

struct SessionConfig {
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString name = "New Session";
    QString folder = "";
    QString protocol = "SSH"; // "SSH", "Serial", "Local", "Mock"

    // SSH settings
    QString host = "127.0.0.1";
    int port = 22;
    QString username = "";
    QString authType = "interactive"; // "interactive", "password", "key", "agent"
    QString keyPath = "";
    QString password = "";
    QString initialCommand = ""; // Command/shell to run on connection (e.g. "zsh", "/bin/bash -l", "tmux new -A -s main")
    int keepaliveInterval = 60;

    // Advanced SSH & Proxy Parameters
    QString proxyType = "None"; // "None", "ProxyJump", "ProxyCommand"
    QString proxyJump = "";     // e.g. "bastion.example.com" or "user@jump1,user@jump2"
    QString proxyCommand = "";  // e.g. "ssh -W %h:%p bastion" or "nc -X 5 -x 127.0.0.1:1080 %h %p"
    QString customConfigFile = ""; // -F /path/to/config
    bool forwardAgent = false;  // -A
    bool compression = false;   // -C
    QString localForward = "";  // Backward compatibility
    QStringList localForwards;  // Multiple -L [bind:]port:host:hostport
    QString remoteForward = ""; // Backward compatibility
    QStringList remoteForwards; // Multiple -R [bind:]port:host:hostport
    QString dynamicForward = ""; // -D [bind_address:]port (SOCKS5 proxy)
    QStringList extraOptions;   // -o Key=Value pairs

    // 2FA / TOTP Settings
    QString totpSecret = "";    // Base32 TOTP secret key
    bool autoSubmit2Fa = false; // Auto-generate and submit 2FA code
    bool showGui2FaPrompt = true; // Show dedicated GUI input dialog for 2FA instead of shell text

    // Serial settings
    QString portName = "";
    int baudRate = 115200;
    int dataBits = 8;
    QString parity = "None";
    QString stopBits = "1";
    QString flowControl = "None";

    // Terminal settings
    QString fontFamily = "monospace";
    int fontSize = 11;
    QString colorScheme = "NiceTerm Dark"; // "NiceTerm Dark", "TeraTerm Green", "Solarized Dark", "Classic Light"
    QString terminalType = "xterm-256color";
    int scrollbackLines = 10000;
    bool cursorBlink = true;
    QString cursorShape = "Block"; // "Block", "Underline", "Bar"

    // Logging settings
    bool autoLog = false;
    QString logDirectory = "";
    QString logFileNamePattern = "%Y%m%d_%H%M%S_{session}.log";
    QString logMode = "Plain"; // "Plain", "Raw", "Timestamped"
    bool logAppend = true;

    QJsonObject toJson() const {
        QJsonObject obj;
        obj["id"] = id;
        obj["name"] = name;
        obj["folder"] = folder;
        obj["protocol"] = protocol;

        // SSH
        obj["host"] = host;
        obj["port"] = port;
        obj["username"] = username;
        obj["authType"] = authType;
        obj["password"] = password;
        obj["initialCommand"] = initialCommand;
        obj["keyPath"] = keyPath;
        obj["keepaliveInterval"] = keepaliveInterval;

        // Advanced SSH & Proxy
        obj["proxyType"] = proxyType;
        obj["proxyJump"] = proxyJump;
        obj["proxyCommand"] = proxyCommand;
        obj["customConfigFile"] = customConfigFile;
        obj["forwardAgent"] = forwardAgent;
        obj["compression"] = compression;
        obj["localForward"] = localForward;
        obj["remoteForward"] = remoteForward;
        obj["dynamicForward"] = dynamicForward;

        QJsonArray lfArr;
        for (const auto& lf : localForwards) lfArr.append(lf);
        obj["localForwards"] = lfArr;

        QJsonArray rfArr;
        for (const auto& rf : remoteForwards) rfArr.append(rf);
        obj["remoteForwards"] = rfArr;

        QJsonArray optsArray;
        for (const auto& opt : extraOptions) {
            optsArray.append(opt);
        }
        obj["extraOptions"] = optsArray;

        // 2FA / TOTP
        obj["totpSecret"] = totpSecret;
        obj["autoSubmit2Fa"] = autoSubmit2Fa;
        obj["showGui2FaPrompt"] = showGui2FaPrompt;

        // Serial
        obj["portName"] = portName;
        obj["baudRate"] = baudRate;
        obj["dataBits"] = dataBits;
        obj["parity"] = parity;
        obj["stopBits"] = stopBits;
        obj["flowControl"] = flowControl;

        // Terminal
        obj["fontFamily"] = fontFamily;
        obj["fontSize"] = fontSize;
        obj["colorScheme"] = colorScheme;
        obj["terminalType"] = terminalType;
        obj["scrollbackLines"] = scrollbackLines;
        obj["cursorBlink"] = cursorBlink;
        obj["cursorShape"] = cursorShape;

        // Logging
        obj["autoLog"] = autoLog;
        obj["logDirectory"] = logDirectory;
        obj["logFileNamePattern"] = logFileNamePattern;
        obj["logMode"] = logMode;
        obj["logAppend"] = logAppend;

        return obj;
    }

    static SessionConfig fromJson(const QJsonObject& obj) {
        SessionConfig cfg;
        if (obj.contains("id")) cfg.id = obj["id"].toString();
        if (obj.contains("name")) cfg.name = obj["name"].toString();
        if (obj.contains("folder")) cfg.folder = obj["folder"].toString();
        if (obj.contains("protocol")) cfg.protocol = obj["protocol"].toString();

        if (obj.contains("host")) cfg.host = obj["host"].toString();
        if (obj.contains("port")) cfg.port = obj["port"].toInt(22);
        if (obj.contains("username")) cfg.username = obj["username"].toString();
        if (obj.contains("authType")) cfg.authType = obj["authType"].toString();
        if (obj.contains("password")) cfg.password = obj["password"].toString();
        if (obj.contains("initialCommand")) cfg.initialCommand = obj["initialCommand"].toString();
        if (obj.contains("keyPath")) cfg.keyPath = obj["keyPath"].toString();
        if (obj.contains("keepaliveInterval")) cfg.keepaliveInterval = obj["keepaliveInterval"].toInt(60);

        if (obj.contains("proxyType")) cfg.proxyType = obj["proxyType"].toString();
        if (obj.contains("proxyJump")) cfg.proxyJump = obj["proxyJump"].toString();
        if (obj.contains("proxyCommand")) cfg.proxyCommand = obj["proxyCommand"].toString();
        if (obj.contains("customConfigFile")) cfg.customConfigFile = obj["customConfigFile"].toString();
        if (obj.contains("forwardAgent")) cfg.forwardAgent = obj["forwardAgent"].toBool(false);
        if (obj.contains("compression")) cfg.compression = obj["compression"].toBool(false);
        if (obj.contains("localForward")) cfg.localForward = obj["localForward"].toString();
        if (obj.contains("remoteForward")) cfg.remoteForward = obj["remoteForward"].toString();
        if (obj.contains("dynamicForward")) cfg.dynamicForward = obj["dynamicForward"].toString();

        if (obj.contains("localForwards") && obj["localForwards"].isArray()) {
            for (const auto& v : obj["localForwards"].toArray()) {
                QString s = v.toString().trimmed();
                if (!s.isEmpty() && !cfg.localForwards.contains(s)) cfg.localForwards.append(s);
            }
        }
        if (cfg.localForwards.isEmpty() && !cfg.localForward.isEmpty()) {
            for (const QString& part : cfg.localForward.split(',', Qt::SkipEmptyParts)) {
                QString t = part.trimmed();
                if (!t.isEmpty() && !cfg.localForwards.contains(t)) cfg.localForwards.append(t);
            }
        }

        if (obj.contains("remoteForwards") && obj["remoteForwards"].isArray()) {
            for (const auto& v : obj["remoteForwards"].toArray()) {
                QString s = v.toString().trimmed();
                if (!s.isEmpty() && !cfg.remoteForwards.contains(s)) cfg.remoteForwards.append(s);
            }
        }
        if (cfg.remoteForwards.isEmpty() && !cfg.remoteForward.isEmpty()) {
            for (const QString& part : cfg.remoteForward.split(',', Qt::SkipEmptyParts)) {
                QString t = part.trimmed();
                if (!t.isEmpty() && !cfg.remoteForwards.contains(t)) cfg.remoteForwards.append(t);
            }
        }

        if (obj.contains("extraOptions") && obj["extraOptions"].isArray()) {
            QJsonArray arr = obj["extraOptions"].toArray();
            cfg.extraOptions.clear();
            for (const auto& v : arr) {
                cfg.extraOptions.append(v.toString());
            }
        }

        if (obj.contains("totpSecret")) cfg.totpSecret = obj["totpSecret"].toString();
        if (obj.contains("autoSubmit2Fa")) cfg.autoSubmit2Fa = obj["autoSubmit2Fa"].toBool(false);
        if (obj.contains("showGui2FaPrompt")) cfg.showGui2FaPrompt = obj["showGui2FaPrompt"].toBool(true);

        if (obj.contains("portName")) cfg.portName = obj["portName"].toString();
        if (obj.contains("baudRate")) cfg.baudRate = obj["baudRate"].toInt(115200);
        if (obj.contains("dataBits")) cfg.dataBits = obj["dataBits"].toInt(8);
        if (obj.contains("parity")) cfg.parity = obj["parity"].toString();
        if (obj.contains("stopBits")) cfg.stopBits = obj["stopBits"].toString();
        if (obj.contains("flowControl")) cfg.flowControl = obj["flowControl"].toString();

        if (obj.contains("fontFamily")) cfg.fontFamily = obj["fontFamily"].toString();
        if (obj.contains("fontSize")) cfg.fontSize = obj["fontSize"].toInt(11);
        if (obj.contains("colorScheme")) cfg.colorScheme = obj["colorScheme"].toString();
        if (obj.contains("terminalType")) cfg.terminalType = obj["terminalType"].toString();
        if (obj.contains("scrollbackLines")) cfg.scrollbackLines = obj["scrollbackLines"].toInt(10000);
        if (obj.contains("cursorBlink")) cfg.cursorBlink = obj["cursorBlink"].toBool(true);
        if (obj.contains("cursorShape")) cfg.cursorShape = obj["cursorShape"].toString();

        if (obj.contains("autoLog")) cfg.autoLog = obj["autoLog"].toBool(false);
        if (obj.contains("logDirectory")) cfg.logDirectory = obj["logDirectory"].toString();
        if (obj.contains("logFileNamePattern")) cfg.logFileNamePattern = obj["logFileNamePattern"].toString();
        if (obj.contains("logMode")) cfg.logMode = obj["logMode"].toString();
        if (obj.contains("logAppend")) cfg.logAppend = obj["logAppend"].toBool(true);

        return cfg;
    }
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONCONFIG_H
