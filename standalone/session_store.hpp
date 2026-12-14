#pragma once

#include "crypto_totp.hpp"
#include "json_min.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace niceterm_cli {

struct SessionConfig {
    std::string id;
    std::string name = "New Session";
    std::string folder;
    std::string protocol = "SSH"; // "SSH", "Serial", "Local"

    // SSH
    std::string host = "127.0.0.1";
    int port = 22;
    std::string username;
    std::string authType = "interactive";
    std::string keyPath;
    std::string password;
    std::string initialCommand;
    int keepaliveInterval = 60;
    std::string proxyType = "None";
    std::string proxyJump;
    std::string proxyCommand;
    std::string customConfigFile;
    bool forwardAgent = false;
    bool compression = false;
    std::vector<std::string> localForwards;
    std::vector<std::string> remoteForwards;
    std::string dynamicForward;
    std::vector<std::string> extraOptions;
    std::string sshBinary;

    // 2FA
    std::string totpSecret;
    bool autoSubmit2Fa = true;

    // Serial / UART
    std::string portName;
    int baudRate = 115200;
    int dataBits = 8;
    std::string parity = "None";
    std::string stopBits = "1";
    std::string flowControl = "None";

    // Logging
    bool autoLog = false;
    std::string logDirectory;
    std::string logFileNamePattern = "%Y%m%d_%H%M%S_{session}.log";
    std::string logMode = "Plain";
    bool logAppend = true;
};

enum class LogMode { Plain, Raw, Timestamped };

class SessionLogger {
public:
    ~SessionLogger() { stop(); }

    bool start(const std::string& path, LogMode mode, bool append) {
        stop();
        std::ios::openmode om = std::ios::binary | (append ? std::ios::app : std::ios::trunc);
        file_.open(path, om);
        if (!file_.is_open()) return false;
        path_ = path;
        mode_ = mode;
        paused_ = false;
        active_ = true;
        return true;
    }

    void stop() {
        if (file_.is_open()) {
            if (active_ && mode_ == LogMode::Timestamped && !lineBuf_.empty()) {
                std::time_t t = std::time(nullptr);
                std::tm tmBuf {};
                localtime_r(&t, &tmBuf);
                char ts[32];
                std::strftime(ts, sizeof(ts), "[%Y-%m-%d %H:%M:%S] ", &tmBuf);
                file_.write(ts, static_cast<std::streamsize>(std::strlen(ts)));
                file_.write(lineBuf_.data(), static_cast<std::streamsize>(lineBuf_.size()));
                file_.flush();
            }
            file_.close();
        }
        active_ = false;
        paused_ = false;
        lineBuf_.clear();
    }

    void pause() { paused_ = true; }
    void resume() { paused_ = false; }
    bool isActive() const { return active_; }
    bool isPaused() const { return paused_; }
    const std::string& path() const { return path_; }

    static std::string stripAnsi(const std::string& in) {
        static const std::regex ansiRe(
            "\x1B\\[[0-9;?]*[ -/]*[@-~]|\x1B\\][^\x07\x1B]*(?:\x07|\x1B\\\\)|\x1B[()*+][0-9A-Za-z]|\x1B[@-Z\\\\-_]");
        return std::regex_replace(in, ansiRe, "");
    }

    void log(const char* data, size_t len) {
        if (!active_ || paused_ || !file_.is_open() || len == 0) return;
        std::string chunk(data, len);
        if (mode_ == LogMode::Raw) {
            file_.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        } else if (mode_ == LogMode::Plain) {
            std::string clean = stripAnsi(chunk);
            file_.write(clean.data(), static_cast<std::streamsize>(clean.size()));
        } else {
            std::string clean = stripAnsi(chunk);
            lineBuf_ += clean;
            size_t pos = 0;
            while (true) {
                size_t nl = lineBuf_.find('\n', pos);
                if (nl == std::string::npos) {
                    lineBuf_ = lineBuf_.substr(pos);
                    break;
                }
                std::string line = lineBuf_.substr(pos, nl - pos + 1);
                std::time_t t = std::time(nullptr);
                std::tm tmBuf {};
                localtime_r(&t, &tmBuf);
                char ts[32];
                std::strftime(ts, sizeof(ts), "[%Y-%m-%d %H:%M:%S] ", &tmBuf);
                file_.write(ts, static_cast<std::streamsize>(std::strlen(ts)));
                file_.write(line.data(), static_cast<std::streamsize>(line.size()));
                pos = nl + 1;
            }
        }
        file_.flush();
    }

    static std::string generateFilename(const std::string& pattern,
                                        const std::string& sessionName,
                                        const std::string& target) {
        std::time_t t = std::time(nullptr);
        std::tm tmBuf {};
        localtime_r(&t, &tmBuf);
        char y[8], m[8], d[8], H[8], M[8], S[8];
        std::strftime(y, sizeof(y), "%Y", &tmBuf);
        std::strftime(m, sizeof(m), "%m", &tmBuf);
        std::strftime(d, sizeof(d), "%d", &tmBuf);
        std::strftime(H, sizeof(H), "%H", &tmBuf);
        std::strftime(M, sizeof(M), "%M", &tmBuf);
        std::strftime(S, sizeof(S), "%S", &tmBuf);

        auto sanitize = [](std::string s) {
            for (char& c : s) {
                if (c == '/' || c == '\\' || c == ':' || c == ' ' || c == '*' || c == '?') c = '_';
            }
            return s.empty() ? std::string("session") : s;
        };

        std::string out = pattern.empty() ? "%Y%m%d_%H%M%S_{session}.log" : pattern;
        auto replaceAll = [&](const std::string& from, const std::string& to) {
            size_t p = 0;
            while ((p = out.find(from, p)) != std::string::npos) {
                out.replace(p, from.size(), to);
                p += to.size();
            }
        };
        replaceAll("%Y", y);
        replaceAll("%m", m);
        replaceAll("%M", m);
        replaceAll("%d", d);
        replaceAll("%D", d);
        replaceAll("%H", H);
        replaceAll("%h", H);
        replaceAll("%s", S);
        replaceAll("%S", S);
        replaceAll("{session}", sanitize(sessionName));
        replaceAll("%n", sanitize(sessionName));
        replaceAll("{host}", sanitize(target));
        return out;
    }

private:
    std::ofstream file_;
    std::string path_;
    LogMode mode_ = LogMode::Plain;
    bool active_ = false;
    bool paused_ = false;
    std::string lineBuf_;
};

inline std::string trimStr(std::string s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string toLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::string readFileString(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
}

inline std::string defaultNiceTermSessionsPath() {
    const char* home = std::getenv("HOME");
    std::string homeStr = home ? std::string(home) : ".";
    std::string niceDir = homeStr + "/.niceterm";

    std::string appCfgContent = readFileString(niceDir + "/app_config.json");
    if (!appCfgContent.empty()) {
        JsonValue doc;
        if (JsonParser::parse(appCfgContent, doc) && doc.contains("sessionConfigPath")) {
            std::string custom = doc.get("sessionConfigPath").asString();
            if (!custom.empty()) return custom;
        }
    }

    struct stat st {};
    std::string primary = niceDir + "/sessions.json";
    if (stat(primary.c_str(), &st) == 0) return primary;

    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string xdgBase = (xdg && xdg[0]) ? std::string(xdg) : (homeStr + "/.config");
    std::string fallback = xdgBase + "/NiceTerm/sessions.json";
    if (stat(fallback.c_str(), &st) == 0) return fallback;

    return primary;
}

inline bool isSessionsFileEncrypted(const std::string& path) {
    std::string raw = readFileString(path);
    if (raw.empty()) return false;
    JsonValue doc;
    if (!JsonParser::parse(raw, doc)) return false;
    return doc.get("encrypted").asBool(false) && doc.contains("ciphertext");
}

inline SessionConfig sessionFromJson(const JsonValue& obj, const std::string& passphrase) {
    SessionConfig cfg;
    if (obj.contains("id")) cfg.id = obj.get("id").asString();
    if (obj.contains("name")) cfg.name = obj.get("name").asString(cfg.name);
    if (obj.contains("folder")) cfg.folder = obj.get("folder").asString();
    if (obj.contains("protocol")) cfg.protocol = obj.get("protocol").asString(cfg.protocol);

    JsonValue dataObj = obj;
    if (obj.get("encrypted").asBool(false) && obj.contains("encryptedData")) {
        std::string plain = decryptEncV1String(obj.get("encryptedData").asString(), passphrase);
        JsonValue inner;
        if (!plain.empty() && JsonParser::parse(plain, inner) && inner.isObject()) {
            dataObj = inner;
        }
    }

    auto decField = [&](const std::string& v) {
        return (v.rfind("enc:v1:", 0) == 0) ? decryptEncV1String(v, passphrase) : v;
    };

    if (dataObj.contains("host")) cfg.host = dataObj.get("host").asString(cfg.host);
    if (dataObj.contains("port")) cfg.port = static_cast<int>(dataObj.get("port").asInt(22));
    if (dataObj.contains("username")) cfg.username = dataObj.get("username").asString();
    if (dataObj.contains("authType")) cfg.authType = dataObj.get("authType").asString(cfg.authType);
    if (dataObj.contains("password")) cfg.password = decField(dataObj.get("password").asString());
    if (dataObj.contains("initialCommand")) cfg.initialCommand = dataObj.get("initialCommand").asString();
    if (dataObj.contains("keyPath")) cfg.keyPath = dataObj.get("keyPath").asString();
    if (dataObj.contains("keepaliveInterval")) cfg.keepaliveInterval = static_cast<int>(dataObj.get("keepaliveInterval").asInt(60));
    if (dataObj.contains("proxyType")) cfg.proxyType = dataObj.get("proxyType").asString("None");
    if (dataObj.contains("proxyJump")) cfg.proxyJump = dataObj.get("proxyJump").asString();
    if (dataObj.contains("proxyCommand")) cfg.proxyCommand = dataObj.get("proxyCommand").asString();
    if (dataObj.contains("customConfigFile")) cfg.customConfigFile = dataObj.get("customConfigFile").asString();
    if (dataObj.contains("sshBinary")) cfg.sshBinary = dataObj.get("sshBinary").asString();
    if (dataObj.contains("forwardAgent")) cfg.forwardAgent = dataObj.get("forwardAgent").asBool(false);
    if (dataObj.contains("compression")) cfg.compression = dataObj.get("compression").asBool(false);
    if (dataObj.contains("dynamicForward")) cfg.dynamicForward = dataObj.get("dynamicForward").asString();
    if (dataObj.contains("totpSecret")) cfg.totpSecret = decField(dataObj.get("totpSecret").asString());
    if (dataObj.contains("autoSubmit2Fa")) cfg.autoSubmit2Fa = dataObj.get("autoSubmit2Fa").asBool(true);

    if (dataObj.contains("localForwards") && dataObj.get("localForwards").isArray()) {
        for (const auto& item : dataObj.get("localForwards").asArray()) {
            std::string s = trimStr(item.asString());
            if (!s.empty()) cfg.localForwards.push_back(s);
        }
    }
    if (dataObj.contains("remoteForwards") && dataObj.get("remoteForwards").isArray()) {
        for (const auto& item : dataObj.get("remoteForwards").asArray()) {
            std::string s = trimStr(item.asString());
            if (!s.empty()) cfg.remoteForwards.push_back(s);
        }
    }
    if (dataObj.contains("extraOptions") && dataObj.get("extraOptions").isArray()) {
        for (const auto& item : dataObj.get("extraOptions").asArray()) {
            std::string s = trimStr(item.asString());
            if (!s.empty()) cfg.extraOptions.push_back(s);
        }
    }

    // Serial / UART
    if (dataObj.contains("portName")) cfg.portName = dataObj.get("portName").asString();
    if (dataObj.contains("baudRate")) cfg.baudRate = static_cast<int>(dataObj.get("baudRate").asInt(115200));
    if (dataObj.contains("dataBits")) cfg.dataBits = static_cast<int>(dataObj.get("dataBits").asInt(8));
    if (dataObj.contains("parity")) cfg.parity = dataObj.get("parity").asString("None");
    if (dataObj.contains("stopBits")) cfg.stopBits = dataObj.get("stopBits").asString("1");
    if (dataObj.contains("flowControl")) cfg.flowControl = dataObj.get("flowControl").asString("None");

    // Logging
    if (obj.contains("autoLog")) cfg.autoLog = obj.get("autoLog").asBool(false);
    if (obj.contains("logDirectory")) cfg.logDirectory = obj.get("logDirectory").asString();
    if (obj.contains("logFileNamePattern")) cfg.logFileNamePattern = obj.get("logFileNamePattern").asString(cfg.logFileNamePattern);
    if (obj.contains("logMode")) cfg.logMode = obj.get("logMode").asString("Plain");
    if (obj.contains("logAppend")) cfg.logAppend = obj.get("logAppend").asBool(true);

    return cfg;
}

inline bool loadSavedSessions(const std::string& path,
                              const std::string& passphrase,
                              std::vector<SessionConfig>& outSessions) {
    outSessions.clear();
    std::string raw = readFileString(path);
    if (raw.empty()) return false;

    JsonValue doc;
    if (!JsonParser::parse(raw, doc) || !doc.isObject()) return false;

    if (doc.get("encrypted").asBool(false) && doc.contains("ciphertext")) {
        std::string plain;
        int iters = static_cast<int>(doc.get("iterations").asInt(100000));
        if (!decryptAes256Gcm(base64Decode(doc.get("salt").asString()),
                              base64Decode(doc.get("iv").asString()),
                              base64Decode(doc.get("tag").asString()),
                              base64Decode(doc.get("ciphertext").asString()),
                              passphrase,
                              iters,
                              plain)) {
            return false;
        }
        if (!JsonParser::parse(plain, doc) || !doc.isObject()) return false;
    }

    if (doc.contains("sessions") && doc.get("sessions").isArray()) {
        for (const auto& s : doc.get("sessions").asArray()) {
            if (s.isObject()) {
                outSessions.push_back(sessionFromJson(s, passphrase));
            }
        }
    }
    return true;
}

} // namespace niceterm_cli
