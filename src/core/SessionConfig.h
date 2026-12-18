#ifndef NICETERM_SESSIONCONFIG_H
#define NICETERM_SESSIONCONFIG_H

#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include "CryptoHelper.h"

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
    QString embeddedKeyId = ""; // Optional ID referencing an EmbeddedKeyConfig in ConfigManager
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
    QString sshBinary = "";     // Custom SSH executable override (empty = use AppConfig default)

    // 2FA / TOTP Settings
    QString totpSecret = "";    // Base32 TOTP secret key
    bool autoSubmit2Fa = true;  // Auto-generate and submit 2FA code (default true when secret is present)
    bool showGui2FaPrompt = true; // Show dedicated GUI input dialog for 2FA instead of shell text

    // Serial settings
    QString portName = "";
    QString serialDeviceMatchMode = "HardwareId"; // "HardwareId", "UsbPath", "FixedPort"
    bool serialRequireExactMatch = true;          // If true, strictly restricts connection to the exact matching device/port
    QString serialUsbPath = "";                   // Physical USB topology / by-path (e.g. "pci-0000:00:14.0-usb-0:11.1.1:1.0-port0" or "11.1.1")
    QString serialSerialNumber = "";              // e.g. "A50285BI" or unique chip ID
    int serialVendorId = 0;                       // e.g. 0x0403 (FTDI)
    int serialProductId = 0;                      // e.g. 0x6001 (FT232R)
    QString serialDescription = "";               // e.g. "FT232R USB UART"
    QString serialManufacturer = "";              // e.g. "FTDI"
    int baudRate = 115200;
    int dataBits = 8;
    QString parity = "None"; // "None", "Even", "Odd", "Mark", "Space"
    QString stopBits = "1";  // "1", "1.5", "2"
    QString flowControl = "None"; // "None", "Hardware", "Software"
    bool localEcho = false;
    QString newlineTx = "CRLF"; // "CRLF", "CR", "LF"
    QString newlineRx = "LF";   // "LF", "CRLF", "Auto"
    bool dtrOnOpen = true;
    bool rtsOnOpen = true;

    // Local Shell settings
    QString localShell = "";        // e.g. "/bin/bash", "powershell.exe", or empty for system default
    QString localShellArgs = "";    // e.g. "-l"
    QString workingDirectory = "";  // e.g. "/home/user" or "C:\Users\User"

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

    bool isRemoteSshOrSftp() const {
        if (protocol.compare("Serial", Qt::CaseInsensitive) == 0 ||
            protocol.compare("Local", Qt::CaseInsensitive) == 0 ||
            protocol.compare("Mock", Qt::CaseInsensitive) == 0) {
            return false;
        }
        return (protocol.compare("SSH", Qt::CaseInsensitive) == 0 ||
                protocol.compare("SFTP", Qt::CaseInsensitive) == 0);
    }

    QJsonObject toJson(bool encryptSecrets = true) const {
        QJsonObject obj;
        obj["id"] = id;
        obj["name"] = name;
        obj["folder"] = folder;
        obj["protocol"] = protocol;

        if (encryptSecrets && protocol == "SSH") {
            // Bundle all SSH connection details and credentials into encrypted envelope
            QJsonObject sshData;
            sshData["host"] = host;
            sshData["port"] = port;
            sshData["username"] = username;
            sshData["authType"] = authType;
            sshData["password"] = password;
            sshData["initialCommand"] = initialCommand;
            sshData["keyPath"] = keyPath;
            if (!embeddedKeyId.isEmpty()) sshData["embeddedKeyId"] = embeddedKeyId;
            sshData["keepaliveInterval"] = keepaliveInterval;

            // Advanced SSH & Proxy
            sshData["proxyType"] = proxyType;
            sshData["proxyJump"] = proxyJump;
            sshData["proxyCommand"] = proxyCommand;
            sshData["customConfigFile"] = customConfigFile;
            sshData["sshBinary"] = sshBinary;
            sshData["forwardAgent"] = forwardAgent;
            sshData["compression"] = compression;
            sshData["localForward"] = localForward;
            sshData["remoteForward"] = remoteForward;
            sshData["dynamicForward"] = dynamicForward;

            QJsonArray lfArr;
            for (const auto& lf : localForwards) lfArr.append(lf);
            sshData["localForwards"] = lfArr;

            QJsonArray rfArr;
            for (const auto& rf : remoteForwards) rfArr.append(rf);
            sshData["remoteForwards"] = rfArr;

            QJsonArray optsArray;
            for (const auto& opt : extraOptions) optsArray.append(opt);
            sshData["extraOptions"] = optsArray;

            // 2FA / TOTP
            sshData["totpSecret"] = totpSecret;
            sshData["autoSubmit2Fa"] = autoSubmit2Fa;
            sshData["showGui2FaPrompt"] = showGui2FaPrompt;

            // Terminal
            sshData["fontFamily"] = fontFamily;
            sshData["fontSize"] = fontSize;
            sshData["colorScheme"] = colorScheme;
            sshData["terminalType"] = terminalType;
            sshData["scrollbackLines"] = scrollbackLines;
            sshData["cursorBlink"] = cursorBlink;
            sshData["cursorShape"] = cursorShape;

            // Logging
            sshData["autoLog"] = autoLog;
            sshData["logDirectory"] = logDirectory;
            sshData["logFileNamePattern"] = logFileNamePattern;
            sshData["logMode"] = logMode;
            sshData["logAppend"] = logAppend;

            QJsonDocument doc(sshData);
            QString cipher = CryptoHelper::encrypt(doc.toJson(QJsonDocument::Compact));

            obj["encrypted"] = true;
            obj["encryptedData"] = cipher;
            return obj;
        }

        // Standard serialization (or non-SSH)
        obj["host"] = host;
        obj["port"] = port;
        obj["username"] = username;
        obj["authType"] = authType;
        obj["password"] = encryptSecrets ? CryptoHelper::encryptString(password) : password;
        obj["initialCommand"] = initialCommand;
        obj["keyPath"] = keyPath;
        if (!embeddedKeyId.isEmpty()) obj["embeddedKeyId"] = embeddedKeyId;
        obj["keepaliveInterval"] = keepaliveInterval;

        // Advanced SSH & Proxy
        obj["proxyType"] = proxyType;
        obj["proxyJump"] = proxyJump;
        obj["proxyCommand"] = proxyCommand;
        obj["customConfigFile"] = customConfigFile;
        obj["sshBinary"] = sshBinary;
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
        obj["totpSecret"] = encryptSecrets ? CryptoHelper::encryptString(totpSecret) : totpSecret;
        obj["autoSubmit2Fa"] = autoSubmit2Fa;
        obj["showGui2FaPrompt"] = showGui2FaPrompt;

        // Serial
        obj["portName"] = portName;
        obj["serialDeviceMatchMode"] = serialDeviceMatchMode;
        obj["serialRequireExactMatch"] = serialRequireExactMatch;
        obj["serialUsbPath"] = serialUsbPath;
        obj["serialSerialNumber"] = serialSerialNumber;
        obj["serialVendorId"] = serialVendorId;
        obj["serialProductId"] = serialProductId;
        obj["serialDescription"] = serialDescription;
        obj["serialManufacturer"] = serialManufacturer;
        obj["baudRate"] = baudRate;
        obj["dataBits"] = dataBits;
        obj["parity"] = parity;
        obj["stopBits"] = stopBits;
        obj["flowControl"] = flowControl;
        obj["localEcho"] = localEcho;
        obj["newlineTx"] = newlineTx;
        obj["newlineRx"] = newlineRx;
        obj["dtrOnOpen"] = dtrOnOpen;
        obj["rtsOnOpen"] = rtsOnOpen;

        // Local Shell
        obj["localShell"] = localShell;
        obj["localShellArgs"] = localShellArgs;
        obj["workingDirectory"] = workingDirectory;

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

        QJsonObject dataObj = obj;
        if (obj.contains("encrypted") && obj["encrypted"].toBool() && obj.contains("encryptedData")) {
            QString cipher = obj["encryptedData"].toString();
            QByteArray plainBytes = CryptoHelper::decrypt(cipher);
            if (!plainBytes.isEmpty()) {
                QJsonDocument doc = QJsonDocument::fromJson(plainBytes);
                if (doc.isObject()) {
                    dataObj = doc.object();
                }
            }
        }

        if (dataObj.contains("host")) cfg.host = dataObj["host"].toString();
        if (dataObj.contains("port")) cfg.port = dataObj["port"].toInt(22);
        if (dataObj.contains("username")) cfg.username = dataObj["username"].toString();
        if (dataObj.contains("authType")) cfg.authType = dataObj["authType"].toString();
        if (dataObj.contains("password")) {
            QString pass = dataObj["password"].toString();
            cfg.password = CryptoHelper::isEncrypted(pass) ? CryptoHelper::decryptString(pass) : pass;
        }
        if (dataObj.contains("initialCommand")) cfg.initialCommand = dataObj["initialCommand"].toString();
        if (dataObj.contains("keyPath")) cfg.keyPath = dataObj["keyPath"].toString();
        if (dataObj.contains("embeddedKeyId")) cfg.embeddedKeyId = dataObj["embeddedKeyId"].toString();
        if (dataObj.contains("keepaliveInterval")) cfg.keepaliveInterval = dataObj["keepaliveInterval"].toInt(60);

        if (dataObj.contains("proxyType")) cfg.proxyType = dataObj["proxyType"].toString();
        if (dataObj.contains("proxyJump")) cfg.proxyJump = dataObj["proxyJump"].toString();
        if (dataObj.contains("proxyCommand")) cfg.proxyCommand = dataObj["proxyCommand"].toString();
        if (dataObj.contains("customConfigFile")) cfg.customConfigFile = dataObj["customConfigFile"].toString();
        if (dataObj.contains("sshBinary")) cfg.sshBinary = dataObj["sshBinary"].toString();
        if (dataObj.contains("forwardAgent")) cfg.forwardAgent = dataObj["forwardAgent"].toBool(false);
        if (dataObj.contains("compression")) cfg.compression = dataObj["compression"].toBool(false);
        if (dataObj.contains("localForward")) cfg.localForward = dataObj["localForward"].toString();
        if (dataObj.contains("remoteForward")) cfg.remoteForward = dataObj["remoteForward"].toString();
        if (dataObj.contains("dynamicForward")) cfg.dynamicForward = dataObj["dynamicForward"].toString();

        if (dataObj.contains("localForwards") && dataObj["localForwards"].isArray()) {
            for (const auto& v : dataObj["localForwards"].toArray()) {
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

        if (dataObj.contains("remoteForwards") && dataObj["remoteForwards"].isArray()) {
            for (const auto& v : dataObj["remoteForwards"].toArray()) {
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

        if (dataObj.contains("extraOptions") && dataObj["extraOptions"].isArray()) {
            QJsonArray arr = dataObj["extraOptions"].toArray();
            cfg.extraOptions.clear();
            for (const auto& v : arr) {
                cfg.extraOptions.append(v.toString());
            }
        }

        if (dataObj.contains("totpSecret")) {
            QString secret = dataObj["totpSecret"].toString();
            cfg.totpSecret = CryptoHelper::isEncrypted(secret) ? CryptoHelper::decryptString(secret) : secret;
        }
        if (dataObj.contains("autoSubmit2Fa")) cfg.autoSubmit2Fa = dataObj["autoSubmit2Fa"].toBool(false);
        if (dataObj.contains("showGui2FaPrompt")) cfg.showGui2FaPrompt = dataObj["showGui2FaPrompt"].toBool(true);

        if (dataObj.contains("portName")) cfg.portName = dataObj["portName"].toString();
        if (dataObj.contains("serialDeviceMatchMode")) cfg.serialDeviceMatchMode = dataObj["serialDeviceMatchMode"].toString("HardwareId");
        if (dataObj.contains("serialRequireExactMatch")) cfg.serialRequireExactMatch = dataObj["serialRequireExactMatch"].toBool(true);
        if (dataObj.contains("serialUsbPath")) cfg.serialUsbPath = dataObj["serialUsbPath"].toString();
        if (dataObj.contains("serialSerialNumber")) cfg.serialSerialNumber = dataObj["serialSerialNumber"].toString();
        if (dataObj.contains("serialVendorId")) cfg.serialVendorId = dataObj["serialVendorId"].toInt(0);
        if (dataObj.contains("serialProductId")) cfg.serialProductId = dataObj["serialProductId"].toInt(0);
        if (dataObj.contains("serialDescription")) cfg.serialDescription = dataObj["serialDescription"].toString();
        if (dataObj.contains("serialManufacturer")) cfg.serialManufacturer = dataObj["serialManufacturer"].toString();
        if (dataObj.contains("baudRate")) cfg.baudRate = dataObj["baudRate"].toInt(115200);
        if (dataObj.contains("dataBits")) cfg.dataBits = dataObj["dataBits"].toInt(8);
        if (dataObj.contains("parity")) cfg.parity = dataObj["parity"].toString();
        if (dataObj.contains("stopBits")) cfg.stopBits = dataObj["stopBits"].toString();
        if (dataObj.contains("flowControl")) cfg.flowControl = dataObj["flowControl"].toString();
        if (dataObj.contains("localEcho")) cfg.localEcho = dataObj["localEcho"].toBool(false);
        if (dataObj.contains("newlineTx")) cfg.newlineTx = dataObj["newlineTx"].toString("CRLF");
        if (dataObj.contains("newlineRx")) cfg.newlineRx = dataObj["newlineRx"].toString("LF");
        if (dataObj.contains("dtrOnOpen")) cfg.dtrOnOpen = dataObj["dtrOnOpen"].toBool(true);
        if (dataObj.contains("rtsOnOpen")) cfg.rtsOnOpen = dataObj["rtsOnOpen"].toBool(true);

        if (dataObj.contains("localShell")) cfg.localShell = dataObj["localShell"].toString();
        if (dataObj.contains("localShellArgs")) cfg.localShellArgs = dataObj["localShellArgs"].toString();
        if (dataObj.contains("workingDirectory")) cfg.workingDirectory = dataObj["workingDirectory"].toString();

        if (dataObj.contains("fontFamily")) cfg.fontFamily = dataObj["fontFamily"].toString();
        if (dataObj.contains("fontSize")) cfg.fontSize = dataObj["fontSize"].toInt(11);
        if (dataObj.contains("colorScheme")) cfg.colorScheme = dataObj["colorScheme"].toString();
        if (dataObj.contains("terminalType")) cfg.terminalType = dataObj["terminalType"].toString();
        if (dataObj.contains("scrollbackLines")) cfg.scrollbackLines = dataObj["scrollbackLines"].toInt(10000);
        if (dataObj.contains("cursorBlink")) cfg.cursorBlink = dataObj["cursorBlink"].toBool(true);
        if (dataObj.contains("cursorShape")) cfg.cursorShape = dataObj["cursorShape"].toString();

        if (dataObj.contains("autoLog")) cfg.autoLog = dataObj["autoLog"].toBool(false);
        if (dataObj.contains("logDirectory")) cfg.logDirectory = dataObj["logDirectory"].toString();
        if (dataObj.contains("logFileNamePattern")) cfg.logFileNamePattern = dataObj["logFileNamePattern"].toString();
        if (dataObj.contains("logMode")) cfg.logMode = dataObj["logMode"].toString();
        if (dataObj.contains("logAppend")) cfg.logAppend = dataObj["logAppend"].toBool(true);

        return cfg;
    }
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONCONFIG_H
