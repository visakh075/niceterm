#pragma once

#include "crypto_totp.hpp"
#include "json_min.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <map>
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
    std::string embeddedKeyId;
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

inline void appLogInfo(const std::string& message, const std::string& customPath);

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
        appLogInfo("SessionLogger started: " + path_, {});
        return true;
    }

    void stop() {
        bool wasActive = active_;
        std::string prevPath = path_;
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
        if (wasActive) {
            appLogInfo("SessionLogger stopped: " + prevPath, {});
        }
    }

    void pause() {
        if (active_ && !paused_) {
            paused_ = true;
            appLogInfo("SessionLogger paused: " + path_, {});
        } else {
            paused_ = true;
        }
    }
    void resume() {
        if (active_ && paused_) {
            paused_ = false;
            appLogInfo("SessionLogger resumed: " + path_, {});
        } else {
            paused_ = false;
        }
    }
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

struct EmbeddedKeyConfig {
    std::string id;
    std::string name;
    std::string keyType = "SSH";
    std::string privateKey;
    std::string encryptedPrivateKey;
    std::string keyPassphrase;
    std::string createdAt;

    bool isValid() const {
        return !id.empty() && !name.empty() &&
               (!privateKey.empty() || !encryptedPrivateKey.empty());
    }
    void scrubSecrets() {
        secureZero(privateKey);
        secureZero(keyPassphrase);
    }
};

struct SessionBundleExtras {
    std::vector<EmbeddedKeyConfig> keys;
    std::vector<JsonValue> workspaces;
    std::vector<JsonValue> folders;
};

inline std::map<std::string, SessionBundleExtras>& sessionBundleCache() {
    static std::map<std::string, SessionBundleExtras> cache;
    return cache;
}

inline EmbeddedKeyConfig embeddedKeyFromJson(const JsonValue& obj) {
    EmbeddedKeyConfig k;
    if (obj.contains("id")) k.id = obj.get("id").asString();
    if (obj.contains("name")) k.name = obj.get("name").asString();
    if (obj.contains("keyType")) k.keyType = obj.get("keyType").asString("SSH");
    if (obj.contains("privateKey")) k.privateKey = obj.get("privateKey").asString();
    if (obj.contains("encryptedPrivateKey")) k.encryptedPrivateKey = obj.get("encryptedPrivateKey").asString();
    if (obj.contains("keyPassphrase")) k.keyPassphrase = obj.get("keyPassphrase").asString();
    if (obj.contains("createdAt")) k.createdAt = obj.get("createdAt").asString();
    return k;
}

inline JsonValue embeddedKeyToJson(const EmbeddedKeyConfig& k) {
    JsonObject obj;
    obj["id"] = JsonValue{k.id};
    obj["name"] = JsonValue{k.name};
    obj["keyType"] = JsonValue{k.keyType};
    if (!k.encryptedPrivateKey.empty()) {
        obj["encryptedPrivateKey"] = JsonValue{k.encryptedPrivateKey};
    } else if (!k.privateKey.empty()) {
        obj["privateKey"] = JsonValue{k.privateKey};
    }
    if (!k.keyPassphrase.empty()) {
        obj["keyPassphrase"] = JsonValue{k.keyPassphrase};
    }
    if (!k.createdAt.empty()) {
        obj["createdAt"] = JsonValue{k.createdAt};
    }
    return JsonValue{std::move(obj)};
}

inline std::string runtimeTempDir() {
    const char* xdgRun = std::getenv("XDG_RUNTIME_DIR");
    if (xdgRun && xdgRun[0] && access(xdgRun, W_OK) == 0) return std::string(xdgRun);
    const char* tmp = std::getenv("TMPDIR");
    if (tmp && tmp[0] && access(tmp, W_OK) == 0) return std::string(tmp);
    return "/tmp";
}

inline bool writeSecureTempFile(const std::string& prefix,
                                const std::string& content,
                                std::string& outPath) {
    std::string tmpl = runtimeTempDir() + "/" + prefix + "_XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    int fd = mkstemp(buf.data());
    if (fd < 0) return false;
    fchmod(fd, S_IRUSR | S_IWUSR);
    size_t off = 0;
    while (off < content.size()) {
        ssize_t n = write(fd, content.data() + off, content.size() - off);
        if (n <= 0) {
            close(fd);
            unlink(buf.data());
            return false;
        }
        off += static_cast<size_t>(n);
    }
    close(fd);
    outPath = std::string(buf.data());
    return true;
}

inline void cleanupSecureTempFile(const std::string& path) {
    if (path.empty()) return;
    int fd = open(path.c_str(), O_RDWR);
    if (fd >= 0) {
        struct stat st {};
        if (fstat(fd, &st) == 0 && st.st_size > 0) {
            std::vector<char> zeros(static_cast<size_t>(std::min<off_t>(st.st_size, 65536)), '\0');
            off_t rem = st.st_size;
            while (rem > 0) {
                size_t chunk = static_cast<size_t>(std::min<off_t>(rem, static_cast<off_t>(zeros.size())));
                if (write(fd, zeros.data(), chunk) <= 0) break;
                rem -= static_cast<off_t>(chunk);
            }
            fsync(fd);
        }
        close(fd);
    }
    unlink(path.c_str());
}

inline bool materializeEmbeddedKey(const EmbeddedKeyConfig& k,
                                   const std::string& vaultPassphrase,
                                   std::string& outTempPath,
                                   std::string* errorOut = nullptr) {
    std::string plain;
    if (!k.privateKey.empty()) {
        plain = k.privateKey;
    } else if (!k.encryptedPrivateKey.empty()) {
        if (vaultPassphrase.empty()) {
            if (errorOut) *errorOut = "Vault passphrase required to unlock embedded key.";
            return false;
        }
        if (!decryptVaultSecret(k.encryptedPrivateKey, vaultPassphrase, plain) || plain.empty()) {
            secureZero(plain);
            if (errorOut) *errorOut = "Failed to decrypt embedded key.";
            return false;
        }
    } else {
        if (errorOut) *errorOut = "Embedded key contains no private key data.";
        return false;
    }
    if (plain.back() != '\n') plain.push_back('\n');
    bool ok = writeSecureTempFile("niceterm_cli_key", plain, outTempPath);
    secureZero(plain);
    if (!ok && errorOut) *errorOut = "Failed to write temporary key file.";
    return ok;
}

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
    if (dataObj.contains("embeddedKeyId")) cfg.embeddedKeyId = dataObj.get("embeddedKeyId").asString();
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

    SessionBundleExtras extras;
    if (doc.contains("keys") && doc.get("keys").isArray()) {
        for (const auto& k : doc.get("keys").asArray()) {
            if (k.isObject()) {
                EmbeddedKeyConfig ek = embeddedKeyFromJson(k);
                if (ek.isValid()) extras.keys.push_back(std::move(ek));
            }
        }
    }
    if (doc.contains("workspaces") && doc.get("workspaces").isArray()) {
        extras.workspaces = doc.get("workspaces").asArray();
    }
    if (doc.contains("folders") && doc.get("folders").isArray()) {
        extras.folders = doc.get("folders").asArray();
    }
    sessionBundleCache()[path] = std::move(extras);
    return true;
}

inline std::vector<EmbeddedKeyConfig> getCachedVaultKeys(const std::string& path) {
    auto it = sessionBundleCache().find(path);
    if (it != sessionBundleCache().end()) return it->second.keys;
    return {};
}

inline EmbeddedKeyConfig findCachedVaultKey(const std::string& path, const std::string& keyId) {
    if (keyId.empty()) return {};
    auto it = sessionBundleCache().find(path);
    if (it != sessionBundleCache().end()) {
        for (const auto& k : it->second.keys) {
            if (k.id == keyId) return k;
        }
    }
    return {};
}

inline std::string generateSessionId() {
    uint8_t b[16] = {};
    RAND_bytes(b, sizeof(b));
    char buf[40];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}

inline JsonValue sessionToJson(const SessionConfig& cfg) {
    JsonObject obj;
    obj["id"] = JsonValue{cfg.id.empty() ? generateSessionId() : cfg.id};
    obj["name"] = JsonValue{cfg.name};
    obj["folder"] = JsonValue{cfg.folder};
    obj["protocol"] = JsonValue{cfg.protocol};

    if (cfg.protocol == "SSH") {
        obj["host"] = JsonValue{cfg.host};
        obj["port"] = JsonValue{static_cast<int64_t>(cfg.port)};
        obj["username"] = JsonValue{cfg.username};
        obj["authType"] = JsonValue{cfg.authType};
        obj["password"] = JsonValue{cfg.password};
        obj["initialCommand"] = JsonValue{cfg.initialCommand};
        obj["keyPath"] = JsonValue{cfg.keyPath};
        if (!cfg.embeddedKeyId.empty()) obj["embeddedKeyId"] = JsonValue{cfg.embeddedKeyId};
        obj["keepaliveInterval"] = JsonValue{static_cast<int64_t>(cfg.keepaliveInterval)};
        obj["proxyType"] = JsonValue{cfg.proxyType};
        obj["proxyJump"] = JsonValue{cfg.proxyJump};
        obj["proxyCommand"] = JsonValue{cfg.proxyCommand};
        obj["customConfigFile"] = JsonValue{cfg.customConfigFile};
        obj["sshBinary"] = JsonValue{cfg.sshBinary};
        obj["forwardAgent"] = JsonValue{cfg.forwardAgent};
        obj["compression"] = JsonValue{cfg.compression};
        obj["dynamicForward"] = JsonValue{cfg.dynamicForward};
        obj["totpSecret"] = JsonValue{cfg.totpSecret};
        obj["autoSubmit2Fa"] = JsonValue{cfg.autoSubmit2Fa};

        JsonArray lf, rf, eo;
        for (const auto& s : cfg.localForwards) lf.push_back(JsonValue{s});
        for (const auto& s : cfg.remoteForwards) rf.push_back(JsonValue{s});
        for (const auto& s : cfg.extraOptions) eo.push_back(JsonValue{s});
        obj["localForwards"] = JsonValue{std::move(lf)};
        obj["remoteForwards"] = JsonValue{std::move(rf)};
        obj["extraOptions"] = JsonValue{std::move(eo)};
    } else if (cfg.protocol == "Serial") {
        obj["portName"] = JsonValue{cfg.portName};
        obj["baudRate"] = JsonValue{static_cast<int64_t>(cfg.baudRate)};
        obj["dataBits"] = JsonValue{static_cast<int64_t>(cfg.dataBits)};
        obj["parity"] = JsonValue{cfg.parity};
        obj["stopBits"] = JsonValue{cfg.stopBits};
        obj["flowControl"] = JsonValue{cfg.flowControl};
    }

    obj["autoLog"] = JsonValue{cfg.autoLog};
    obj["logDirectory"] = JsonValue{cfg.logDirectory};
    obj["logFileNamePattern"] = JsonValue{cfg.logFileNamePattern};
    obj["logMode"] = JsonValue{cfg.logMode};
    obj["logAppend"] = JsonValue{cfg.logAppend};
    return JsonValue{std::move(obj)};
}

inline void ensureParentDir(const std::string& filePath) {
    size_t slash = filePath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) return;
    std::string dir = filePath.substr(0, slash);
    std::string cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && cur.size() > 1) mkdir(cur.c_str(), 0755);
    }
    mkdir(cur.c_str(), 0755);
}

inline bool saveSessionsFile(const std::string& path,
                             const std::string& passphrase,
                             const std::vector<SessionConfig>& sessions) {
    ensureParentDir(path);
    JsonArray arr;
    for (const auto& s : sessions) arr.push_back(sessionToJson(s));

    JsonObject root;
    root["sessions"] = JsonValue{std::move(arr)};
    auto cacheIt = sessionBundleCache().find(path);
    if (cacheIt != sessionBundleCache().end()) {
        if (!cacheIt->second.folders.empty()) {
            root["folders"] = JsonValue{cacheIt->second.folders};
        }
        if (!cacheIt->second.workspaces.empty()) {
            root["workspaces"] = JsonValue{cacheIt->second.workspaces};
        }
        if (!passphrase.empty() && !cacheIt->second.keys.empty()) {
            JsonArray kArr;
            for (const auto& k : cacheIt->second.keys) kArr.push_back(embeddedKeyToJson(k));
            root["keys"] = JsonValue{std::move(kArr)};
        }
    }
    std::string jsonText = JsonWriter::stringify(JsonValue{std::move(root)}, 2);

    std::string finalOut = jsonText;
    if (!passphrase.empty()) {
        const int kIters = 600000;
        std::vector<uint8_t> salt, iv, tag, cipher;
        if (!encryptAes256Gcm(jsonText, passphrase, salt, iv, tag, cipher, kIters)) {
            secureZero(jsonText);
            return false;
        }
        secureZero(jsonText);
        JsonObject env;
        env["formatVersion"] = JsonValue{static_cast<int64_t>(3)};
        env["encrypted"] = JsonValue{true};
        env["kdf"] = JsonValue{std::string("PBKDF2-SHA256")};
        env["iterations"] = JsonValue{static_cast<int64_t>(kIters)};
        env["salt"] = JsonValue{base64Encode(salt)};
        env["iv"] = JsonValue{base64Encode(iv)};
        env["tag"] = JsonValue{base64Encode(tag)};
        env["ciphertext"] = JsonValue{base64Encode(cipher)};
        finalOut = JsonWriter::stringify(JsonValue{std::move(env)}, 2);
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out.write(finalOut.data(), static_cast<std::streamsize>(finalOut.size()));
    return out.good();
}

inline void saveAppConfigSessionsPath(const std::string& sessionsPath) {
    const char* home = std::getenv("HOME");
    std::string niceDir = (home ? std::string(home) : ".") + "/.niceterm";
    std::string appCfgPath = niceDir + "/app_config.json";
    ensureParentDir(appCfgPath);

    JsonValue doc;
    std::string raw = readFileString(appCfgPath);
    if (!raw.empty() && JsonParser::parse(raw, doc) && doc.isObject()) {
        auto obj = doc.asObject();
        obj["sessionConfigPath"] = JsonValue{sessionsPath};
        std::string text = JsonWriter::stringify(JsonValue{std::move(obj)}, 2);
        std::ofstream out(appCfgPath, std::ios::binary | std::ios::trunc);
        if (out.is_open()) out.write(text.data(), static_cast<std::streamsize>(text.size()));
    } else {
        JsonObject obj;
        obj["sessionConfigPath"] = JsonValue{sessionsPath};
        std::string text = JsonWriter::stringify(JsonValue{std::move(obj)}, 2);
        std::ofstream out(appCfgPath, std::ios::binary | std::ios::trunc);
        if (out.is_open()) out.write(text.data(), static_cast<std::streamsize>(text.size()));
    }
}

inline std::vector<SessionConfig> parseSshConfigFile(const std::string& path) {
    std::vector<SessionConfig> out;
    std::ifstream f(path);
    if (!f.is_open()) return out;

    SessionConfig cur;
    bool inHost = false;
    std::string line;
    auto flushCur = [&]() {
        if (inHost && !cur.name.empty() &&
            cur.name.find('*') == std::string::npos &&
            cur.name.find('?') == std::string::npos) {
            if (cur.host.empty()) cur.host = cur.name;
            cur.id = generateSessionId();
            out.push_back(cur);
        }
    };

    while (std::getline(f, line)) {
        std::string t = trimStr(line);
        if (t.empty() || t[0] == '#') continue;
        std::istringstream iss(t);
        std::string key;
        iss >> key;
        std::string val;
        std::getline(iss, val);
        val = trimStr(val);
        std::string lkey = toLowerStr(key);
        if (lkey == "host") {
            flushCur();
            cur = SessionConfig{};
            cur.folder = "SSH Import";
            cur.protocol = "SSH";
            cur.name = val;
            cur.host = val;
            inHost = true;
        } else if (inHost) {
            if (lkey == "hostname") cur.host = val;
            else if (lkey == "user") cur.username = val;
            else if (lkey == "port") cur.port = std::atoi(val.c_str());
            else if (lkey == "identityfile") { cur.keyPath = val; cur.authType = "key"; }
            else if (lkey == "proxyjump") { cur.proxyType = "ProxyJump"; cur.proxyJump = val; }
            else if (lkey == "proxycommand") { cur.proxyType = "ProxyCommand"; cur.proxyCommand = val; }
        }
    }
    flushCur();
    return out;
}

inline std::string generateUuid() {
    uint8_t bytes[16] = {};
    if (RAND_bytes(bytes, 16) != 1) {
        std::time_t now = std::time(nullptr);
        std::ostringstream oss;
        oss << "cli-" << now << "-" << getpid();
        return oss.str();
    }
    bytes[6] = (bytes[6] & 0x0F) | 0x40;
    bytes[8] = (bytes[8] & 0x3F) | 0x80;
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) oss << '-';
        oss << std::setw(2) << static_cast<int>(bytes[i]);
    }
    return oss.str();
}

inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

inline std::string sessionToJsonString(const SessionConfig& s, const std::string& indent = "    ") {
    std::ostringstream oss;
    auto strArr = [&](const std::vector<std::string>& arr) {
        oss << "[";
        for (size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << "\"" << jsonEscape(arr[i]) << "\"";
        }
        oss << "]";
    };
    const std::string i2 = indent + "  ";
    oss << indent << "{\n";
    oss << i2 << "\"id\": \"" << jsonEscape(s.id.empty() ? generateUuid() : s.id) << "\",\n";
    oss << i2 << "\"name\": \"" << jsonEscape(s.name) << "\",\n";
    oss << i2 << "\"folder\": \"" << jsonEscape(s.folder) << "\",\n";
    oss << i2 << "\"protocol\": \"" << jsonEscape(s.protocol) << "\",\n";
    oss << i2 << "\"host\": \"" << jsonEscape(s.host) << "\",\n";
    oss << i2 << "\"port\": " << s.port << ",\n";
    oss << i2 << "\"username\": \"" << jsonEscape(s.username) << "\",\n";
    oss << i2 << "\"authType\": \"" << jsonEscape(s.authType) << "\",\n";
    oss << i2 << "\"password\": \"" << jsonEscape(s.password) << "\",\n";
    oss << i2 << "\"initialCommand\": \"" << jsonEscape(s.initialCommand) << "\",\n";
    oss << i2 << "\"keyPath\": \"" << jsonEscape(s.keyPath) << "\",\n";
    oss << i2 << "\"keepaliveInterval\": " << s.keepaliveInterval << ",\n";
    oss << i2 << "\"proxyType\": \"" << jsonEscape(s.proxyType) << "\",\n";
    oss << i2 << "\"proxyJump\": \"" << jsonEscape(s.proxyJump) << "\",\n";
    oss << i2 << "\"proxyCommand\": \"" << jsonEscape(s.proxyCommand) << "\",\n";
    oss << i2 << "\"customConfigFile\": \"" << jsonEscape(s.customConfigFile) << "\",\n";
    oss << i2 << "\"sshBinary\": \"" << jsonEscape(s.sshBinary) << "\",\n";
    oss << i2 << "\"forwardAgent\": " << (s.forwardAgent ? "true" : "false") << ",\n";
    oss << i2 << "\"compression\": " << (s.compression ? "true" : "false") << ",\n";
    oss << i2 << "\"dynamicForward\": \"" << jsonEscape(s.dynamicForward) << "\",\n";
    oss << i2 << "\"localForwards\": "; strArr(s.localForwards); oss << ",\n";
    oss << i2 << "\"remoteForwards\": "; strArr(s.remoteForwards); oss << ",\n";
    oss << i2 << "\"extraOptions\": "; strArr(s.extraOptions); oss << ",\n";
    oss << i2 << "\"totpSecret\": \"" << jsonEscape(s.totpSecret) << "\",\n";
    oss << i2 << "\"autoSubmit2Fa\": " << (s.autoSubmit2Fa ? "true" : "false") << ",\n";
    oss << i2 << "\"portName\": \"" << jsonEscape(s.portName) << "\",\n";
    oss << i2 << "\"baudRate\": " << s.baudRate << ",\n";
    oss << i2 << "\"dataBits\": " << s.dataBits << ",\n";
    oss << i2 << "\"parity\": \"" << jsonEscape(s.parity) << "\",\n";
    oss << i2 << "\"stopBits\": \"" << jsonEscape(s.stopBits) << "\",\n";
    oss << i2 << "\"flowControl\": \"" << jsonEscape(s.flowControl) << "\",\n";
    oss << i2 << "\"autoLog\": " << (s.autoLog ? "true" : "false") << ",\n";
    oss << i2 << "\"logDirectory\": \"" << jsonEscape(s.logDirectory) << "\",\n";
    oss << i2 << "\"logFileNamePattern\": \"" << jsonEscape(s.logFileNamePattern) << "\",\n";
    oss << i2 << "\"logMode\": \"" << jsonEscape(s.logMode) << "\",\n";
    oss << i2 << "\"logAppend\": " << (s.logAppend ? "true" : "false") << "\n";
    oss << indent << "}";
    return oss.str();
}

inline std::string resolveCliAppLogPath(const std::string& customPath = {}) {
    if (!customPath.empty()) return customPath;
    if (const char* envLog = std::getenv("NICETERM_CLI_LOG_FILE"); envLog && envLog[0] != '\0') {
        return std::string(envLog);
    }
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        std::string baseDir = std::string(home) + "/.niceterm";
        ::mkdir(baseDir.c_str(), 0700);
        std::string logDir = baseDir + "/logs";
        ::mkdir(logDir.c_str(), 0700);
        std::string candidate = logDir + "/niceterm-cli.log";
        std::ofstream probe(candidate, std::ios::app);
        if (probe.is_open()) return candidate;
    }
    const char* tmpDir = std::getenv("TMPDIR");
    std::string tmpBase = (tmpDir && tmpDir[0] != '\0') ? std::string(tmpDir) : "/tmp";
    while (tmpBase.size() > 1 && tmpBase.back() == '/') tmpBase.pop_back();
    return tmpBase + "/niceterm-cli.log";
}

inline void appLogWrite(const std::string& level,
                        const std::string& message,
                        const std::string& customPath = {}) {
    static std::mutex logMtx;
    std::lock_guard<std::mutex> lock(logMtx);
    std::string path = resolveCliAppLogPath(customPath);
    std::ofstream out(path, std::ios::app);
    if (!out.is_open()) return;
    std::time_t t = std::time(nullptr);
    std::tm tmBuf {};
    localtime_r(&t, &tmBuf);
    char ts[32];
    std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmBuf);
    out << "[" << ts << "] [" << level << "] " << message << "\n";
    out.flush();
}

inline void appLogInfo(const std::string& message, const std::string& customPath = {}) {
    appLogWrite("INFO", message, customPath);
}

inline void appLogWarn(const std::string& message, const std::string& customPath = {}) {
    appLogWrite("WARN", message, customPath);
}

inline std::vector<std::string> readAppLogLines(size_t maxLines = 1000,
                                                const std::string& customPath = {}) {
    std::string path = resolveCliAppLogPath(customPath);
    std::ifstream in(path);
    if (!in.is_open()) return {};
    std::deque<std::string> ring;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        ring.push_back(std::move(line));
        if (maxLines > 0 && ring.size() > maxLines) {
            ring.pop_front();
        }
    }
    return {ring.begin(), ring.end()};
}

inline bool clearAppLog(const std::string& customPath = {}) {
    std::string path = resolveCliAppLogPath(customPath);
    std::ofstream out(path, std::ios::trunc);
    return out.is_open();
}

inline bool saveSavedSessions(const std::string& path,
                              const std::string& passphrase,
                              const std::vector<SessionConfig>& sessions,
                              bool encryptFile) {
    return saveSessionsFile(path, encryptFile ? passphrase : std::string(), sessions);
}

} // namespace niceterm_cli
