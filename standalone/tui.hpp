#pragma once

#include "session_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace niceterm_cli {

inline void tuiWrite(int fd, const std::string& s) {
    size_t off = 0;
    while (off < s.size()) {
        ssize_t n = ::write(fd, s.data() + off, s.size() - off);
        if (n <= 0) break;
        off += static_cast<size_t>(n);
    }
}

inline void setScrollRegion(int rows) {
    if (rows < 3) return;
    std::ostringstream oss;
    oss << "\x1b" << "7"
        << "\x1b[1;" << (rows - 1) << "r"
        << "\x1b" << "8";
    tuiWrite(STDOUT_FILENO, oss.str());
}

inline void resetScrollRegion(int rows) {
    std::ostringstream oss;
    oss << "\x1b[r\x1b[" << rows << ";1H\x1b[2K\x1b[0m";
    tuiWrite(STDOUT_FILENO, oss.str());
}

inline void drawStatusBar(int rows,
                          int cols,
                          const SessionConfig& cfg,
                          const SessionLogger& logger) {
    if (rows < 2 || cols < 20) return;

    std::string left = " NiceTerm  |  " + cfg.name + "  (";
    if (cfg.protocol == "SSH") {
        if (!cfg.username.empty()) left += cfg.username + "@";
        left += cfg.host + ":" + std::to_string(cfg.port);
        if (!cfg.totpSecret.empty()) left += " [2FA]";
        if (!cfg.embeddedKeyId.empty()) left += " [VaultKey]";
        else if (!cfg.keyPath.empty()) left += " [Key]";
    } else if (cfg.protocol == "Serial") {
        left += (cfg.portName.empty() ? "UART" : cfg.portName) + " @ " + std::to_string(cfg.baudRate);
    } else {
        left += "Local Shell";
    }
    left += ")";

    std::string right;
    if (logger.isActive()) {
        std::string fname = logger.path();
        size_t slash = fname.find_last_of('/');
        if (slash != std::string::npos) fname = fname.substr(slash + 1);
        right = logger.isPaused()
            ? ("LOG: PAUSED (" + fname + ")")
            : ("LOG: REC (" + fname + ")");
    } else {
        right = "LOG: OFF";
    }
    right += "  |  Ctrl+]: Menu ";

    int pad = cols - static_cast<int>(left.size() + right.size());
    if (pad < 1) {
        int maxLeft = std::max(10, cols - static_cast<int>(right.size()) - 1);
        if (static_cast<int>(left.size()) > maxLeft) {
            left = left.substr(0, static_cast<size_t>(maxLeft - 3)) + "...";
        }
        pad = std::max(1, cols - static_cast<int>(left.size() + right.size()));
    }

    std::ostringstream oss;
    oss << "\x1b" << "7"
        << "\x1b[" << rows << ";1H"
        << "\x1b[0;48;5;24;38;5;255m"
        << left << std::string(static_cast<size_t>(pad), ' ') << right
        << "\x1b[0m"
        << "\x1b" << "8";
    tuiWrite(STDOUT_FILENO, oss.str());
}

enum class PickerAction {
    ConnectSession,
    Quit
};

inline std::string promptLineTui(const std::string& label, const std::string& curVal = "", bool secret = false) {
    struct termios orig {}, cooked {};
    tcgetattr(STDIN_FILENO, &orig);
    cooked = orig;
    cooked.c_lflag |= (ICANON | ECHO);
    if (secret) cooked.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &cooked);

    tuiWrite(STDOUT_FILENO, "\x1b[?25h\n  \x1b[1;36m" + label + "\x1b[0m");
    if (!curVal.empty()) {
        tuiWrite(STDOUT_FILENO, secret ? " [****]" : (" [" + curVal + "]"));
    }
    tuiWrite(STDOUT_FILENO, ": ");

    std::string line;
    std::getline(std::cin, line);
    line = trimStr(line);

    tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    tuiWrite(STDOUT_FILENO, "\x1b[?25l");
    return line.empty() ? curVal : line;
}

inline int readTuiKey(const struct termios& rawMode) {
    // Returns:
    //  >=0: ASCII char
    //  1000: Up, 1001: Down, 1002: Delete
    //  1010..1014: F1..F5
    char c = 0;
    if (::read(STDIN_FILENO, &c, 1) <= 0) return -1;
    unsigned char uc = static_cast<unsigned char>(c);
    if (uc != 0x1b) return static_cast<int>(uc);

    char seq[4] = {0, 0, 0, 0};
    struct termios tmp = rawMode;
    tmp.c_cc[VMIN] = 0;
    tmp.c_cc[VTIME] = 1;
    tcsetattr(STDIN_FILENO, TCSANOW, &tmp);
    ssize_t n = ::read(STDIN_FILENO, seq, 4);
    tcsetattr(STDIN_FILENO, TCSANOW, &rawMode);

    if (n <= 0) return 0x1b;
    if (seq[0] == '[') {
        if (seq[1] == 'A') return 1000;
        if (seq[1] == 'B') return 1001;
        if (seq[1] == 'C') return 1006; // Right
        if (seq[1] == 'D') return 1005; // Left
        if (seq[1] == '5' && seq[2] == '~') return 1003; // PgUp
        if (seq[1] == '6' && seq[2] == '~') return 1004; // PgDn
        if (seq[1] == '3' && seq[2] == '~') return 1002; // Delete
        if (seq[1] == '1' && seq[2] == '5' && seq[3] == '~') return 1014; // F5
    } else if (seq[0] == 'O') {
        if (seq[1] == 'P') return 1010; // F1
        if (seq[1] == 'Q') return 1011; // F2
        if (seq[1] == 'R') return 1012; // F3
        if (seq[1] == 'S') return 1013; // F4
    }
    return 0;
}

inline void getTuiViewportSize(int& rows, int& cols) {
    struct winsize ws {};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        rows = ws.ws_row;
        cols = ws.ws_col;
    } else {
        rows = 24;
        cols = 80;
    }
}

inline std::string runFileBrowserTui(const std::string& startDir,
                                     const std::string& title,
                                     const struct termios& rawMode,
                                     bool pickDirectory = false) {
    std::string curDir = startDir;
    if (curDir.empty()) {
        const char* home = std::getenv("HOME");
        curDir = home ? std::string(home) : ".";
    }
    struct stat stCheck {};
    if (stat(curDir.c_str(), &stCheck) != 0 || !S_ISDIR(stCheck.st_mode)) {
        const char* home = std::getenv("HOME");
        curDir = home ? std::string(home) : ".";
    }

    struct Entry {
        std::string name;
        std::string fullPath;
        bool isDir;
    };

    size_t cursor = 0;
    size_t scrollOff = 0;
    bool showHidden = true;

    while (true) {
        std::vector<Entry> entries;
        if (pickDirectory) {
            entries.push_back({"[Select This Directory]", curDir, false});
        }
        if (curDir != "/") {
            size_t slash = curDir.find_last_of('/');
            std::string parent = (slash == std::string::npos || slash == 0) ? "/" : curDir.substr(0, slash);
            entries.push_back({"..", parent, true});
        }

        std::vector<Entry> dirs, files;
        if (DIR* d = opendir(curDir.c_str())) {
            while (struct dirent* ent = readdir(d)) {
                std::string name = ent->d_name;
                if (name == "." || name == "..") continue;
                if (!showHidden && name[0] == '.') continue;
                std::string full = (curDir == "/" ? "" : curDir) + "/" + name;
                struct stat st {};
                bool isDir = (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
                if (isDir) dirs.push_back({name + "/", full, true});
                else if (!pickDirectory) files.push_back({name, full, false});
            }
            closedir(d);
        }
        auto byName = [](const Entry& a, const Entry& b) { return a.name < b.name; };
        std::sort(dirs.begin(), dirs.end(), byName);
        std::sort(files.begin(), files.end(), byName);
        entries.insert(entries.end(), dirs.begin(), dirs.end());
        entries.insert(entries.end(), files.begin(), files.end());

        if (entries.empty()) cursor = 0;
        else if (cursor >= entries.size()) cursor = entries.size() - 1;

        int rows = 24, cols = 80;
        getTuiViewportSize(rows, cols);
        size_t maxVisible = static_cast<size_t>(std::max(5, rows - 7));
        if (cursor < scrollOff) scrollOff = cursor;
        if (cursor >= scrollOff + maxVisible) scrollOff = cursor - maxVisible + 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m=== " << title << " ===\x1b[0m\n";
        oss << "  \x1b[33mDir:\x1b[0m " << curDir << "\n";
        oss << "  \x1b[2mUp/Down: Move  |  Enter: Open/Select  |  .: Toggle Hidden  |  t: Type Path  |  Esc: Cancel\x1b[0m\n\n";

        size_t endIdx = std::min(entries.size(), scrollOff + maxVisible);
        for (size_t i = scrollOff; i < endIdx; ++i) {
            bool active = (i == cursor);
            if (active) oss << "  \x1b[1;44;97m > ";
            else oss << "    ";
            if (entries[i].isDir) oss << "\x1b[36m[DIR] ";
            oss << entries[i].name;
            if (active) oss << " \x1b[0m\n";
            else oss << "\x1b[0m\n";
        }
        if (entries.size() > maxVisible) {
            oss << "\n  \x1b[2m(" << (cursor + 1) << "/" << entries.size() << ")\x1b[0m\n";
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        int k = readTuiKey(rawMode);
        if (k < 0 || k == 0x1b) return "";
        if (k == 1000 && cursor > 0) --cursor;
        else if (k == 1001 && cursor + 1 < entries.size()) ++cursor;
        else if (k == 1003) { cursor = (cursor > maxVisible) ? (cursor - maxVisible) : 0; }
        else if (k == 1004 && !entries.empty()) { cursor = std::min(entries.size() - 1, cursor + maxVisible); }
        else if (k == '.') { showHidden = !showHidden; cursor = 0; scrollOff = 0; }
        else if (k == 't' || k == 'T') {
            std::string typed = promptLineTui("Enter path", curDir);
            if (!typed.empty()) return typed;
        } else if (k == '\r' || k == '\n') {
            if (entries.empty()) continue;
            const auto& chosen = entries[cursor];
            if (chosen.isDir) {
                curDir = chosen.fullPath;
                cursor = 0;
                scrollOff = 0;
            } else {
                return chosen.fullPath;
            }
        }
    }
}

inline std::vector<std::string> splitCommaList(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string item;
    while (std::getline(iss, item, ',')) {
        std::string t = trimStr(item);
        if (!t.empty()) out.push_back(t);
    }
    return out;
}

inline std::string joinCommaList(const std::vector<std::string>& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i > 0) out += ", ";
        out += v[i];
    }
    return out;
}

inline std::string detectKeyTypeCli(const std::string& pem) {
    if (pem.find("BEGIN OPENSSH PRIVATE KEY") != std::string::npos) return "OpenSSH";
    if (pem.find("BEGIN RSA PRIVATE KEY") != std::string::npos) return "RSA";
    if (pem.find("BEGIN EC PRIVATE KEY") != std::string::npos) return "ECDSA";
    if (pem.find("BEGIN DSA PRIVATE KEY") != std::string::npos) return "DSA";
    if (pem.find("BEGIN ENCRYPTED PRIVATE KEY") != std::string::npos) return "PKCS#8 (Encrypted)";
    if (pem.find("BEGIN PRIVATE KEY") != std::string::npos) return "PKCS#8";
    return "SSH";
}

inline void runKeyVaultTui(const std::string& sessionsPath,
                           const std::string& passphrase,
                           bool isEncrypted,
                           const std::vector<SessionConfig>& savedSessions,
                           const struct termios& rawMode) {
    if (!isEncrypted || passphrase.empty()) {
        tuiWrite(STDOUT_FILENO, "\x1b[2J\x1b[H\x1b[1;33mEmbedded Key Vault requires an encrypted sessions file.\x1b[0m\r\n"
                                "Use 'Session File Security / Password...' in the main menu or `niceterm-cli --encrypt-sessions`.\r\n"
                                "\r\nPress any key to return...");
        readTuiKey(rawMode);
        return;
    }

    const char* homeEnv = std::getenv("HOME");
    std::string homeStr = homeEnv ? std::string(homeEnv) : ".";
    size_t cursor = 0;
    std::string statusMsg;

    while (true) {
        auto& keys = sessionBundleCache()[sessionsPath].keys;
        size_t totalRows = keys.size() + 1; // +1 for Import action
        if (cursor >= totalRows) cursor = totalRows - 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "  \x1b[1;37mEmbedded SSH Key Vault\x1b[0m  |  " << keys.size() << " key(s)  (scrypt + AES-256-GCM)\n";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "  \x1b[33ma/Enter\x1b[0m: Import  \x1b[33mp\x1b[0m: Passphrase  \x1b[33mr\x1b[0m: Rename  \x1b[33md\x1b[0m: Delete  \x1b[33mq/Esc\x1b[0m: Back\n";
        if (!statusMsg.empty()) oss << "  \x1b[32m" << statusMsg << "\x1b[0m\n";
        oss << "\n";

        for (size_t i = 0; i < keys.size(); ++i) {
            const auto& k = keys[i];
            std::string prot = k.encryptedPrivateKey.empty() ? "AES-GCM" : "scrypt";
            if (!k.keyPassphrase.empty()) prot += "+Pass";
            std::string line = k.name + "  (" + k.keyType + ", " + prot + ")";
            if (i == cursor) oss << "  \x1b[1;44;97m * " << line << " \x1b[0m\n";
            else oss << "    " << line << "\n";
        }
        std::string importLabel = "[+ Import SSH Key File...]";
        if (cursor == keys.size()) oss << "  \x1b[1;44;97m > " << importLabel << " \x1b[0m\n";
        else oss << "    \x1b[36m" << importLabel << "\x1b[0m\n";

        tuiWrite(STDOUT_FILENO, oss.str());
        int k = readTuiKey(rawMode);
        if (k < 0 || k == 0x1b || k == 'q' || k == 'Q') return;

        if (k == 1000 && cursor > 0) --cursor;
        else if (k == 1001 && cursor + 1 < totalRows) ++cursor;
        else if (k == 'a' || k == 'A' || ((k == '\r' || k == '\n') && cursor == keys.size())) {
            std::string picked = runFileBrowserTui(homeStr + "/.ssh", "Select SSH Private Key to Import", rawMode, false);
            if (!picked.empty()) {
                std::string rawPem = readFileString(picked);
                if (rawPem.find("PRIVATE KEY") == std::string::npos) {
                    secureZero(rawPem);
                    statusMsg = "Not a valid SSH/PEM private key.";
                } else {
                    size_t sl = picked.find_last_of('/');
                    std::string defName = (sl != std::string::npos) ? picked.substr(sl + 1) : picked;
                    std::string keyName = promptLineTui("Key Name", defName);
                    if (keyName.empty()) keyName = defName;
                    std::string keyPass = promptLineTui("OpenSSH Key Passphrase (optional)", "", true);

                    EmbeddedKeyConfig ek;
                    ek.id = generateSessionId();
                    ek.name = keyName;
                    ek.keyType = detectKeyTypeCli(rawPem);
                    ek.encryptedPrivateKey = encryptVaultSecret(rawPem, passphrase);
                    ek.keyPassphrase = keyPass;
                    secureZero(rawPem);
                    secureZero(keyPass);
                    if (ek.encryptedPrivateKey.empty()) {
                        statusMsg = "Failed to encrypt key.";
                    } else {
                        keys.push_back(std::move(ek));
                        saveSessionsFile(sessionsPath, passphrase, savedSessions);
                        statusMsg = "Imported key: " + keyName;
                        cursor = keys.size() - 1;
                    }
                }
            }
        } else if ((k == 'p' || k == 'P') && cursor < keys.size()) {
            std::string newPass = promptLineTui("Key Passphrase (leave empty to remove)", "", true);
            secureZero(keys[cursor].keyPassphrase);
            keys[cursor].keyPassphrase = newPass;
            secureZero(newPass);
            saveSessionsFile(sessionsPath, passphrase, savedSessions);
            statusMsg = keys[cursor].keyPassphrase.empty() ? "Removed key passphrase." : "Updated key passphrase.";
        } else if ((k == 'r' || k == 'R') && cursor < keys.size()) {
            std::string newName = promptLineTui("Rename Key", keys[cursor].name);
            if (!newName.empty()) {
                keys[cursor].name = newName;
                saveSessionsFile(sessionsPath, passphrase, savedSessions);
                statusMsg = "Renamed key to: " + newName;
            }
        } else if ((k == 'd' || k == 'D') && cursor < keys.size()) {
            std::string ans = promptLineTui("Delete key '" + keys[cursor].name + "'? (y/N)", "n");
            if (toLowerStr(ans) == "y" || toLowerStr(ans) == "yes") {
                std::string removed = keys[cursor].name;
                keys[cursor].scrubSecrets();
                keys.erase(keys.begin() + static_cast<ptrdiff_t>(cursor));
                saveSessionsFile(sessionsPath, passphrase, savedSessions);
                statusMsg = "Deleted key: " + removed;
            }
        }
    }
}

inline void runListEditorTui(const std::string& title,
                             const std::string& itemLabel,
                             const std::string& hint,
                             std::vector<std::string>& items,
                             const struct termios& rawMode) {
    size_t cursor = 0;
    std::string statusMsg;
    while (true) {
        size_t totalRows = items.size() + 1; // +1 for Add Entry
        if (cursor >= totalRows) cursor = totalRows - 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m=== " << title << " (" << items.size() << ") ===\x1b[0m\n";
        oss << "  \x1b[33mUp/Dn\x1b[0m: Move  \x1b[33mEnter\x1b[0m: Edit/Add  \x1b[33ma\x1b[0m: Add  \x1b[33md/Del\x1b[0m: Delete  \x1b[33mq/Esc\x1b[0m: Back\n";
        if (!statusMsg.empty()) oss << "  \x1b[32m" << statusMsg << "\x1b[0m\n";
        oss << "\n";

        for (size_t i = 0; i < items.size(); ++i) {
            bool active = (i == cursor);
            if (active) oss << "  \x1b[1;44;97m > " << (i + 1) << ". " << items[i] << " \x1b[0m\n";
            else oss << "    " << (i + 1) << ". " << items[i] << "\n";
        }
        std::string addLabel = "[ + Add " + itemLabel + " ]";
        if (cursor == items.size()) oss << "  \x1b[1;44;97m > " << addLabel << " \x1b[0m\n";
        else oss << "    \x1b[36m" << addLabel << "\x1b[0m\n";

        tuiWrite(STDOUT_FILENO, oss.str());
        int k = readTuiKey(rawMode);
        statusMsg.clear();
        if (k < 0 || k == 0x1b || k == 'q' || k == 'Q') return;
        if (k == 1000 && cursor > 0) --cursor;
        else if (k == 1001 && cursor + 1 < totalRows) ++cursor;
        else if (k == 'a' || k == 'A' || ((k == '\r' || k == '\n') && cursor == items.size())) {
            std::string val = trimStr(promptLineTui("Add " + itemLabel + " (" + hint + ")", ""));
            if (!val.empty()) {
                items.push_back(val);
                cursor = items.size() - 1;
                statusMsg = "Added: " + val;
            }
        } else if ((k == '\r' || k == '\n') && cursor < items.size()) {
            std::string val = trimStr(promptLineTui("Edit " + itemLabel + " (empty = remove)", items[cursor]));
            if (val.empty()) {
                statusMsg = "Removed: " + items[cursor];
                items.erase(items.begin() + static_cast<ptrdiff_t>(cursor));
            } else {
                items[cursor] = val;
                statusMsg = "Updated entry.";
            }
        } else if ((k == 'd' || k == 'D' || k == 1002) && cursor < items.size()) {
            statusMsg = "Removed: " + items[cursor];
            items.erase(items.begin() + static_cast<ptrdiff_t>(cursor));
        }
    }
}

inline bool runSessionEditorTui(SessionConfig& cfg,
                                bool isNew,
                                const struct termios& rawMode,
                                const std::string& sessionsPath = "") {
    if (isNew && cfg.id.empty()) cfg.id = generateSessionId();

    struct Field {
        std::string label;
        std::string value;
        int action; // 0=edit, 1=protocol, 2=auth, 3=autolog, 4=logmode, 5=save, 6=cancel, 7=proxyType, 8=forwardAgent, 9=compression, 10=auto2fa, 11=logAppend
    };

    size_t sel = 0;
    size_t scrollOff = 0;
    const char* homeEnv = std::getenv("HOME");
    std::string homeStr = homeEnv ? std::string(homeEnv) : ".";

    while (true) {
        std::vector<Field> fields;
        fields.push_back({"Name", cfg.name, 0});
        fields.push_back({"Folder", cfg.folder, 0});
        fields.push_back({"Protocol (Enter to cycle)", cfg.protocol, 1});

        if (cfg.protocol == "SSH") {
            fields.push_back({"Host", cfg.host, 0});
            fields.push_back({"Port", std::to_string(cfg.port), 0});
            fields.push_back({"Username", cfg.username, 0});
            fields.push_back({"Auth Type (Enter to cycle)", cfg.authType, 2});
            fields.push_back({"Private Key Path (Browse)", cfg.keyPath, 0});
            std::string vaultKeyLabel = "(None)";
            if (!cfg.embeddedKeyId.empty() && !sessionsPath.empty()) {
                EmbeddedKeyConfig ek = findCachedVaultKey(sessionsPath, cfg.embeddedKeyId);
                vaultKeyLabel = ek.isValid() ? (ek.name + " (" + ek.keyType + ")") : ("Missing (" + cfg.embeddedKeyId + ")");
            }
            fields.push_back({"Embedded Key Vault (Enter to cycle)", vaultKeyLabel, 12});
            fields.push_back({"Password", cfg.password.empty() ? "" : "********", 0});
            fields.push_back({"TOTP 2FA Secret", cfg.totpSecret.empty() ? "" : "********", 0});
            fields.push_back({"Auto Submit 2FA (toggle)", cfg.autoSubmit2Fa ? "true" : "false", 10});
            fields.push_back({"Test 2FA OTP (Enter to test)", cfg.totpSecret.empty() ? "(No secret set)" : "Press Enter to generate", 13});
            fields.push_back({"Proxy Type (Enter to cycle)", cfg.proxyType, 7});
            if (cfg.proxyType == "ProxyJump") {
                fields.push_back({"ProxyJump", cfg.proxyJump, 0});
            } else if (cfg.proxyType == "ProxyCommand") {
                fields.push_back({"ProxyCommand", cfg.proxyCommand, 0});
            }
            fields.push_back({"Custom SSH Config -F (Browse)", cfg.customConfigFile, 0});
            fields.push_back({"Forward Agent -A (toggle)", cfg.forwardAgent ? "true" : "false", 8});
            fields.push_back({"Compression -C (toggle)", cfg.compression ? "true" : "false", 9});
            fields.push_back({"Keepalive Interval (sec)", std::to_string(cfg.keepaliveInterval), 0});
            auto summarizeList = [](const std::vector<std::string>& v) -> std::string {
                if (v.empty()) return "";
                std::string s = std::to_string(v.size()) + " entry(s): " + v[0];
                if (v.size() > 1) s += ", ...";
                return s;
            };
            fields.push_back({"Local Forwards (-L) [Edit List]", summarizeList(cfg.localForwards), 14});
            fields.push_back({"Remote Forwards (-R) [Edit List]", summarizeList(cfg.remoteForwards), 15});
            fields.push_back({"Dynamic SOCKS (-D)", cfg.dynamicForward, 0});
            fields.push_back({"Extra -o Options [Edit List]", summarizeList(cfg.extraOptions), 16});
            fields.push_back({"Initial Command", cfg.initialCommand, 0});
        } else if (cfg.protocol == "Serial") {
            fields.push_back({"UART Port (Browse /dev)", cfg.portName.empty() ? "/dev/ttyUSB0" : cfg.portName, 0});
            fields.push_back({"Baud Rate", std::to_string(cfg.baudRate), 0});
            fields.push_back({"Data Bits", std::to_string(cfg.dataBits), 0});
            fields.push_back({"Parity", cfg.parity, 0});
            fields.push_back({"Stop Bits", cfg.stopBits, 0});
            fields.push_back({"Flow Control", cfg.flowControl, 0});
        }

        fields.push_back({"Auto Log (toggle)", cfg.autoLog ? "true" : "false", 3});
        fields.push_back({"Log Mode (Enter to cycle)", cfg.logMode, 4});
        fields.push_back({"Log Append (toggle)", cfg.logAppend ? "true" : "false", 11});
        fields.push_back({"Log Directory (Browse)", cfg.logDirectory.empty() ? "~/.niceterm/logs" : cfg.logDirectory, 0});
        fields.push_back({"Log Filename Pattern", cfg.logFileNamePattern, 0});
        fields.push_back({"[ Save Session ]", "", 5});
        fields.push_back({"[ Cancel ]", "", 6});

        if (sel >= fields.size()) sel = fields.size() - 1;
        int rows = 24, cols = 80;
        getTuiViewportSize(rows, cols);
        size_t maxVisible = static_cast<size_t>(std::max(5, rows - 6));
        if (sel < scrollOff) scrollOff = sel;
        if (sel >= scrollOff + maxVisible) scrollOff = sel - maxVisible + 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m=== " << (isNew ? "New Session" : "Edit Session: " + cfg.name) << " ===\x1b[0m\n";
        oss << "  \x1b[2mUp/Down/PgUp/PgDn: Move  |  Enter: Edit/Browse/Toggle  |  Esc: Cancel\x1b[0m\n\n";
        size_t endIdx = std::min(fields.size(), scrollOff + maxVisible);
        for (size_t i = scrollOff; i < endIdx; ++i) {
            bool active = (i == sel);
            if (active) oss << "  \x1b[1;44;97m > ";
            else oss << "    ";
            oss << fields[i].label;
            if (fields[i].action != 5 && fields[i].action != 6) {
                oss << ": \x1b[33m" << (fields[i].value.empty() ? "<empty>" : fields[i].value);
            }
            if (active) oss << " \x1b[0m\n";
            else oss << "\x1b[0m\n";
        }
        if (fields.size() > maxVisible) {
            oss << "\n  \x1b[2m(" << (sel + 1) << "/" << fields.size() << ")\x1b[0m\n";
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        int k = readTuiKey(rawMode);
        if (k < 0 || k == 0x1b) return false;
        if (k == 1000 && sel > 0) --sel;
        else if (k == 1001 && sel + 1 < fields.size()) ++sel;
        else if (k == 1003) sel = (sel > maxVisible) ? (sel - maxVisible) : 0;
        else if (k == 1004) sel = std::min(fields.size() - 1, sel + maxVisible);
        else if (k == '\r' || k == '\n') {
            const auto& f = fields[sel];
            if (f.action == 6) return false;
            if (f.action == 5) return true;
            if (f.action == 1) {
                if (cfg.protocol == "SSH") cfg.protocol = "Serial";
                else if (cfg.protocol == "Serial") cfg.protocol = "Local";
                else cfg.protocol = "SSH";
            } else if (f.action == 2) {
                if (cfg.authType == "interactive") cfg.authType = "key";
                else if (cfg.authType == "key") cfg.authType = "password";
                else if (cfg.authType == "password") cfg.authType = "agent";
                else cfg.authType = "interactive";
            } else if (f.action == 3) {
                cfg.autoLog = !cfg.autoLog;
            } else if (f.action == 4) {
                if (cfg.logMode == "Plain") cfg.logMode = "Raw";
                else if (cfg.logMode == "Raw") cfg.logMode = "Timestamped";
                else cfg.logMode = "Plain";
            } else if (f.action == 7) {
                if (cfg.proxyType == "None") cfg.proxyType = "ProxyJump";
                else if (cfg.proxyType == "ProxyJump") cfg.proxyType = "ProxyCommand";
                else cfg.proxyType = "None";
            } else if (f.action == 8) {
                cfg.forwardAgent = !cfg.forwardAgent;
            } else if (f.action == 9) {
                cfg.compression = !cfg.compression;
            } else if (f.action == 10) {
                cfg.autoSubmit2Fa = !cfg.autoSubmit2Fa;
            } else if (f.action == 13) {
                while (true) {
                    std::ostringstream otpOss;
                    otpOss << "\x1b[2J\x1b[H\x1b[1;36m=== 2FA TOTP Verification ===\x1b[0m\r\n\r\n";
                    if (cfg.totpSecret.empty()) {
                        otpOss << "  \x1b[1;33mNo TOTP 2FA Secret configured.\x1b[0m\r\n";
                    } else {
                        std::string code = generateTotp(cfg.totpSecret);
                        int rem = 30 - static_cast<int>(std::time(nullptr) % 30);
                        if (code.empty()) {
                            otpOss << "  \x1b[1;31mInvalid Base32 TOTP secret.\x1b[0m\r\n";
                        } else {
                            otpOss << "  Current OTP Code : \x1b[1;32m" << code << "\x1b[0m\r\n";
                            otpOss << "  Valid For        : \x1b[33m" << rem << "s\x1b[0m\r\n";
                        }
                    }
                    otpOss << "\r\n  \x1b[2mr/Enter: Refresh  |  Any other key: Back\x1b[0m\r\n";
                    tuiWrite(STDOUT_FILENO, otpOss.str());
                    int rk = readTuiKey(rawMode);
                    if (rk == 'r' || rk == 'R' || rk == '\r' || rk == '\n') continue;
                    break;
                }
            } else if (f.action == 11) {
                cfg.logAppend = !cfg.logAppend;
            } else if (f.action == 12) {
                auto vKeys = sessionsPath.empty() ? std::vector<EmbeddedKeyConfig>{} : getCachedVaultKeys(sessionsPath);
                if (vKeys.empty()) {
                    cfg.embeddedKeyId.clear();
                } else if (cfg.embeddedKeyId.empty()) {
                    cfg.embeddedKeyId = vKeys[0].id;
                    if (cfg.authType == "interactive") cfg.authType = "key";
                } else {
                    size_t pos = vKeys.size();
                    for (size_t vi = 0; vi < vKeys.size(); ++vi) {
                        if (vKeys[vi].id == cfg.embeddedKeyId) { pos = vi; break; }
                    }
                    if (pos + 1 < vKeys.size()) cfg.embeddedKeyId = vKeys[pos + 1].id;
                    else cfg.embeddedKeyId.clear();
                }
            } else if (f.action == 14) {
                runListEditorTui("Local Forwards (-L)", "Local Forward", "e.g. 8080:localhost:80", cfg.localForwards, rawMode);
            } else if (f.action == 15) {
                runListEditorTui("Remote Forwards (-R)", "Remote Forward", "e.g. 9000:localhost:3000", cfg.remoteForwards, rawMode);
            } else if (f.action == 16) {
                runListEditorTui("Extra -o Options", "SSH Option", "e.g. StrictHostKeyChecking=no", cfg.extraOptions, rawMode);
            } else {
                if (f.label == "Name") cfg.name = promptLineTui("Session Name", cfg.name);
                else if (f.label == "Folder") cfg.folder = promptLineTui("Folder", cfg.folder);
                else if (f.label == "Host") cfg.host = promptLineTui("SSH Host", cfg.host);
                else if (f.label == "Port") cfg.port = std::atoi(promptLineTui("SSH Port", std::to_string(cfg.port)).c_str());
                else if (f.label == "Username") cfg.username = promptLineTui("Username", cfg.username);
                else if (f.label == "Private Key Path (Browse)") {
                    std::string picked = runFileBrowserTui(homeStr + "/.ssh", "Select SSH Private Key", rawMode, false);
                    if (!picked.empty()) {
                        cfg.keyPath = picked;
                        if (cfg.authType == "interactive") cfg.authType = "key";
                    }
                }
                else if (f.label == "Password") cfg.password = promptLineTui("Password", cfg.password, true);
                else if (f.label == "TOTP 2FA Secret") cfg.totpSecret = promptLineTui("Base32 TOTP Secret", cfg.totpSecret, true);
                else if (f.label == "ProxyJump") cfg.proxyJump = promptLineTui("ProxyJump (e.g. user@bastion)", cfg.proxyJump);
                else if (f.label == "ProxyCommand") cfg.proxyCommand = promptLineTui("ProxyCommand (e.g. ssh -W %h:%p jump)", cfg.proxyCommand);
                else if (f.label == "Custom SSH Config -F (Browse)") {
                    std::string picked = runFileBrowserTui(homeStr + "/.ssh", "Select SSH Config File (-F)", rawMode, false);
                    if (!picked.empty()) cfg.customConfigFile = picked;
                }
                else if (f.label == "Keepalive Interval (sec)") cfg.keepaliveInterval = std::atoi(promptLineTui("Keepalive Interval (sec)", std::to_string(cfg.keepaliveInterval)).c_str());
                else if (f.label == "Dynamic SOCKS (-D)") cfg.dynamicForward = promptLineTui("Dynamic SOCKS Port/Bind (-D)", cfg.dynamicForward);
                else if (f.label == "Initial Command") cfg.initialCommand = promptLineTui("Initial Command", cfg.initialCommand);
                else if (f.label == "UART Port (Browse /dev)") {
                    std::string picked = runFileBrowserTui("/dev", "Select UART/Serial Device", rawMode, false);
                    if (!picked.empty()) cfg.portName = picked;
                }
                else if (f.label == "Baud Rate") cfg.baudRate = std::atoi(promptLineTui("Baud Rate", std::to_string(cfg.baudRate)).c_str());
                else if (f.label == "Data Bits") cfg.dataBits = std::atoi(promptLineTui("Data Bits", std::to_string(cfg.dataBits)).c_str());
                else if (f.label == "Parity") cfg.parity = promptLineTui("Parity (None/Even/Odd)", cfg.parity);
                else if (f.label == "Stop Bits") cfg.stopBits = promptLineTui("Stop Bits (1/2)", cfg.stopBits);
                else if (f.label == "Flow Control") cfg.flowControl = promptLineTui("Flow Control (None/Hardware/Software)", cfg.flowControl);
                else if (f.label == "Log Directory (Browse)") {
                    std::string start = cfg.logDirectory.empty() ? (homeStr + "/.niceterm/logs") : cfg.logDirectory;
                    std::string picked = runFileBrowserTui(start, "Select Log Directory", rawMode, true);
                    if (!picked.empty()) cfg.logDirectory = picked;
                }
                else if (f.label == "Log Filename Pattern") cfg.logFileNamePattern = promptLineTui("Log Filename Pattern", cfg.logFileNamePattern);
            }
        }
    }
}

inline int runSshImportTui(std::vector<SessionConfig>& savedSessions,
                             const struct termios& rawMode,
                             const std::string& sessionsPath = "",
                             const std::string& passphrase = "",
                             bool isEncrypted = false) {
    const char* home = std::getenv("HOME");
    std::string startDir = (home ? std::string(home) : ".") + "/.ssh";
    std::string sshPath = runFileBrowserTui(startDir, "Select SSH Config File to Import", rawMode, false);
    if (sshPath.empty()) return 0;
    std::string targetFolder = "SSH Config";
    bool updateExisting = true;
    bool importVaultKeys = false;
    auto imported = parseSshConfigFile(sshPath, targetFolder);
    if (imported.empty()) {
        tuiWrite(STDOUT_FILENO, "\n  No hosts found in " + sshPath + ". Press Enter...");
        readTuiKey(rawMode);
        return 0;
    }

    std::vector<bool> selected(imported.size(), true);
    size_t cursor = 0;
    size_t scrollOff = 0;

    while (true) {
        int rows = 24, cols = 80;
        getTuiViewportSize(rows, cols);
        size_t maxVisible = static_cast<size_t>(std::max(5, rows - 8));
        if (cursor < scrollOff) scrollOff = cursor;
        if (cursor >= scrollOff + maxVisible) scrollOff = cursor - maxVisible + 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m=== Import from " << sshPath << " ===\x1b[0m\n";
        oss << "  Folder: \x1b[33m" << targetFolder << "\x1b[0m  |  Update Existing: \x1b[33m"
            << (updateExisting ? "ON" : "OFF") << "\x1b[0m  |  Vault Keys: \x1b[33m"
            << (isEncrypted ? (importVaultKeys ? "ON" : "OFF") : "N/A (Plain file)") << "\x1b[0m\n";
        oss << "  \x1b[2mUp/Dn: Move | Space: Toggle | a: All | f: Folder | u: Update | k: Vault Keys | Enter: Import | Esc: Cancel\x1b[0m\n\n";
        size_t endIdx = std::min(imported.size(), scrollOff + maxVisible);
        for (size_t i = scrollOff; i < endIdx; ++i) {
            const auto& s = imported[i];
            std::string mark = selected[i] ? "[x]" : "[ ]";
            if (i == cursor) oss << "  \x1b[1;44;97m > " << mark << " ";
            else oss << "    " << mark << " ";
            oss << s.name << " (" << (s.username.empty() ? std::string() : s.username + "@")
                << s.host << ":" << s.port << ")";
            if (s.proxyType == "ProxyJump" && !s.proxyJump.empty()) oss << " [J:" << s.proxyJump << "]";
            else if (s.proxyType == "ProxyCommand" && !s.proxyCommand.empty()) oss << " [ProxyCmd]";
            if (!s.localForwards.empty() || !s.remoteForwards.empty() || !s.dynamicForward.empty()) oss << " [Fwd]";
            if (i == cursor) oss << " \x1b[0m\n";
            else oss << "\n";
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        int k = readTuiKey(rawMode);
        if (k < 0 || k == 0x1b) return 0;
        if (k == 1000 && cursor > 0) --cursor;
        else if (k == 1001 && cursor + 1 < imported.size()) ++cursor;
        else if (k == ' ') selected[cursor] = !selected[cursor];
        else if (k == 'a' || k == 'A') {
            bool anyUnselected = std::find(selected.begin(), selected.end(), false) != selected.end();
            std::fill(selected.begin(), selected.end(), anyUnselected);
        } else if (k == 'u' || k == 'U') {
            updateExisting = !updateExisting;
        } else if (k == 'k' || k == 'K') {
            if (isEncrypted) importVaultKeys = !importVaultKeys;
        } else if (k == 'f' || k == 'F') {
            std::string nf = promptLineTui("Target Folder", targetFolder);
            if (!nf.empty()) targetFolder = nf;
        } else if (k == '\r' || k == '\n') {
            bool hasKeysToImport = false;
            for (size_t i = 0; i < imported.size(); ++i) {
                if (selected[i] && !imported[i].keyPath.empty()) {
                    hasKeysToImport = true;
                    break;
                }
            }
            if (isEncrypted && hasKeysToImport && !importVaultKeys) {
                std::string ans = promptLineTui("Import referenced SSH key(s) into Embedded Key Vault? (y/N)", "n");
                if (toLowerStr(ans) == "y" || toLowerStr(ans) == "yes") {
                    importVaultKeys = true;
                }
            }
            std::vector<SessionConfig> chosen;
            std::map<std::string, std::string> importedKeyMap;
            for (size_t i = 0; i < imported.size(); ++i) {
                if (selected[i]) {
                    SessionConfig cfg = imported[i];
                    cfg.folder = targetFolder;
                    if (importVaultKeys && isEncrypted && !cfg.keyPath.empty()) {
                        if (importedKeyMap.find(cfg.keyPath) == importedKeyMap.end()) {
                            std::string keyPass = promptLineTui("Passphrase for key " + cfg.keyPath + " (optional)", "", true);
                            std::string newKeyId;
                            if (importKeyFileToVault(sessionsPath, passphrase, cfg.keyPath, keyPass, newKeyId)) {
                                importedKeyMap[cfg.keyPath] = newKeyId;
                            } else {
                                importedKeyMap[cfg.keyPath] = "";
                            }
                            secureZero(keyPass);
                        }
                        if (!importedKeyMap[cfg.keyPath].empty()) {
                            cfg.embeddedKeyId = importedKeyMap[cfg.keyPath];
                        }
                    }
                    chosen.push_back(std::move(cfg));
                }
            }
            int count = upsertImportedSessions(savedSessions, chosen, updateExisting);
            if (count > 0) {
                appLogInfo("Imported/updated " + std::to_string(count) + " SSH host(s) from " + sshPath + " into folder '" + targetFolder + "'");
            }
            return count;
        }
    }
}

inline void runAppLogTui(const struct termios& rawMode,
                         const std::string& customLogPath = {}) {
    std::string logPath = resolveCliAppLogPath(customLogPath);
    std::vector<std::string> allLines = readAppLogLines(1000, logPath);
    std::string filter;
    std::string statusMsg;
    bool followBottom = true;
    size_t scrollOff = 0;

    while (true) {
        std::string lf = toLowerStr(filter);
        std::vector<std::string> shown;
        shown.reserve(allLines.size());
        for (const auto& line : allLines) {
            if (lf.empty() || toLowerStr(line).find(lf) != std::string::npos) {
                shown.push_back(line);
            }
        }

        int rows = 24, cols = 80;
        getTuiViewportSize(rows, cols);
        size_t maxVisible = static_cast<size_t>(std::max(5, rows - 8));
        size_t maxScroll = shown.size() > maxVisible ? (shown.size() - maxVisible) : 0;
        if (followBottom) {
            scrollOff = maxScroll;
        } else if (scrollOff > maxScroll) {
            scrollOff = maxScroll;
        }

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "  \x1b[1;97mApplication Logs\x1b[0m  |  " << shown.size() << " line(s)\n";
        oss << "  \x1b[2mFile: " << logPath << "\x1b[0m\n";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "  \x1b[33mUp/Dn/PgUp/PgDn\x1b[0m: Scroll  \x1b[33mg/G\x1b[0m: Top/End  \x1b[33mr\x1b[0m: Refresh  \x1b[33mc\x1b[0m: Clear  \x1b[33mq/Esc\x1b[0m: Back\n";
        if (!filter.empty()) oss << "  \x1b[33mFilter:\x1b[0m " << filter << "\n";
        if (!statusMsg.empty()) oss << "  \x1b[32m" << statusMsg << "\x1b[0m\n";
        oss << "\n";

        if (shown.empty()) {
            oss << "  \x1b[2m(No log entries" << (filter.empty() ? "" : " matching filter") << ")\x1b[0m\n";
        } else {
            size_t endIdx = std::min(shown.size(), scrollOff + maxVisible);
            size_t maxCols = static_cast<size_t>(std::max(20, cols - 4));
            for (size_t i = scrollOff; i < endIdx; ++i) {
                std::string line = shown[i];
                if (line.size() > maxCols) line = line.substr(0, maxCols - 3) + "...";
                if (line.find("[WARN]") != std::string::npos || line.find("[ERROR]") != std::string::npos) {
                    oss << "  \x1b[33m" << line << "\x1b[0m\n";
                } else {
                    oss << "  " << line << "\n";
                }
            }
            if (shown.size() > maxVisible) {
                oss << "  \x1b[2m(Lines " << (scrollOff + 1) << "-" << endIdx << " of " << shown.size() << ")\x1b[0m\n";
            }
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        int k = readTuiKey(rawMode);
        statusMsg.clear();
        if (k < 0) return;
        if (k == 0x1b) {
            if (!filter.empty()) {
                filter.clear();
                followBottom = true;
            } else {
                return;
            }
        } else if ((k == 'q' || k == 'Q') && filter.empty()) {
            return;
        } else if (k == 1000) { // Up
            followBottom = false;
            if (scrollOff > 0) --scrollOff;
        } else if (k == 1001) { // Down
            if (scrollOff < maxScroll) ++scrollOff;
            if (scrollOff >= maxScroll) followBottom = true;
        } else if (k == 1003) { // PgUp
            followBottom = false;
            scrollOff = (scrollOff > maxVisible) ? (scrollOff - maxVisible) : 0;
        } else if (k == 1004) { // PgDn
            scrollOff = std::min(maxScroll, scrollOff + maxVisible);
            if (scrollOff >= maxScroll) followBottom = true;
        } else if (k == 'g' && filter.empty()) {
            followBottom = false;
            scrollOff = 0;
        } else if (k == 'G' && filter.empty()) {
            followBottom = true;
            scrollOff = maxScroll;
        } else if ((k == 'r' || k == 'R') && filter.empty()) {
            allLines = readAppLogLines(1000, logPath);
            followBottom = true;
            statusMsg = "Logs refreshed.";
        } else if ((k == 'c' || k == 'C') && filter.empty()) {
            if (clearAppLog(logPath)) {
                allLines.clear();
                scrollOff = 0;
                followBottom = true;
                statusMsg = "Application log cleared.";
            } else {
                statusMsg = "Failed to clear application log.";
            }
        } else if (k == 127 || k == '\b') {
            if (!filter.empty()) {
                filter.pop_back();
                followBottom = true;
            }
        } else if (k >= 32 && k < 127) {
            filter.push_back(static_cast<char>(k));
            followBottom = true;
        }
    }
}

inline std::string runSessionFileSecurityTui(const std::string& sessionsPath,
                                               std::string& passphrase,
                                               bool& isEncrypted,
                                               const std::vector<SessionConfig>& savedSessions) {
    std::string newPass = promptLineTui("New passphrase (empty = save as plain JSON)", "", true);
    if (newPass.empty()) {
        if (!getCachedVaultKeys(sessionsPath).empty()) {
            return "Vault keys present: cannot save as plain JSON.";
        }
        std::string confirm = promptLineTui("Save sessions file as UNENCRYPTED plain JSON? (y/N)", "n");
        if (toLowerStr(confirm) != "y" && toLowerStr(confirm) != "yes") {
            return "Cancelled.";
        }
        if (saveSessionsFile(sessionsPath, "", savedSessions)) {
            secureZero(passphrase);
            passphrase.clear();
            isEncrypted = false;
            appLogInfo("Sessions file saved as plain JSON: " + sessionsPath);
            return "Sessions file saved as plain JSON.";
        }
        return "Failed to save sessions file.";
    }

    std::string confirmPass = promptLineTui("Confirm new passphrase", "", true);
    if (newPass != confirmPass) {
        secureZero(newPass);
        secureZero(confirmPass);
        return "Passphrases do not match.";
    }
    secureZero(confirmPass);

    // Re-wrap any existing vault keys under the new file passphrase
    auto& keys = sessionBundleCache()[sessionsPath].keys;
    for (auto& ek : keys) {
        if (!ek.encryptedPrivateKey.empty()) {
            std::string rawPem;
            if (!decryptVaultSecret(ek.encryptedPrivateKey, passphrase, rawPem)) {
                secureZero(newPass);
                return "Failed to re-wrap vault key '" + ek.name + "' with old passphrase.";
            }
            ek.encryptedPrivateKey = encryptVaultSecret(rawPem, newPass);
            secureZero(rawPem);
        }
    }

    if (saveSessionsFile(sessionsPath, newPass, savedSessions)) {
        secureZero(passphrase);
        passphrase = newPass;
        secureZero(newPass);
        isEncrypted = true;
        appLogInfo("Sessions file encrypted/passphrase updated: " + sessionsPath);
        return "Sessions file encrypted and saved.";
    }
    secureZero(newPass);
    return "Failed to save encrypted sessions file.";
}

inline void runSwitchSessionsFileTui(std::string& sessionsPath,
                                     std::string& passphrase,
                                     bool& isEncrypted,
                                     std::vector<SessionConfig>& savedSessions,
                                     const struct termios& rawMode) {
    size_t slash = sessionsPath.find_last_of('/');
    std::string startDir = (slash != std::string::npos && slash > 0) ? sessionsPath.substr(0, slash) : ".";
    std::string newPath = runFileBrowserTui(startDir, "Select Sessions JSON File (or press 't' to create new)", rawMode, false);
    if (newPath.empty()) return;

    struct stat st {};
    if (stat(newPath.c_str(), &st) == 0) {
        std::string pass;
        bool enc = isSessionsFileEncrypted(newPath);
        if (enc) {
            pass = promptLineTui("Passphrase for encrypted file", "", true);
        }
        std::vector<SessionConfig> loaded;
        if (loadSavedSessions(newPath, pass, loaded)) {
            sessionsPath = newPath;
            passphrase = pass;
            isEncrypted = enc;
            savedSessions = std::move(loaded);
            saveAppConfigSessionsPath(sessionsPath);
        } else {
            tuiWrite(STDOUT_FILENO, "\n  \x1b[31mFailed to load/decrypt " + newPath + ".\x1b[0m Press Enter...");
            readTuiKey(rawMode);
        }
    } else {
        std::string pass = promptLineTui("Optional passphrase for new file (empty = plain)", "", true);
        std::vector<SessionConfig> emptyList;
        if (saveSessionsFile(newPath, pass, emptyList)) {
            sessionsPath = newPath;
            passphrase = pass;
            isEncrypted = !pass.empty();
            savedSessions.clear();
            saveAppConfigSessionsPath(sessionsPath);
        }
    }
}

inline PickerAction runInteractivePicker(std::vector<SessionConfig>& savedSessions,
                                         std::string& sessionsPath,
                                         std::string& passphrase,
                                         bool& isEncrypted,
                                         SessionConfig& outConfig) {
    struct MenuItem {
        std::string label;
        std::string badge;
        std::string detail;
        std::string folderPath;
        int indent = 0;
        int kind; // -2 = folder, -1 = section header, 0 = saved session, 1..7 = actions
        size_t sessionIdx = 0;
    };

    struct termios orig {}, raw {};
    tcgetattr(STDIN_FILENO, &orig);
    raw = orig;
    raw.c_iflag &= ~static_cast<tcflag_t>(IXON);
    raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    size_t selected = 0;
    size_t scrollOff = 0;
    std::string filter;
    std::string statusMsg;
    std::set<std::string> expandedFolders;

    tuiWrite(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l");

    auto cleanupAndExit = [&](PickerAction act) {
        tcsetattr(STDIN_FILENO, TCSANOW, &orig);
        tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");
        return act;
    };

    while (true) {
        std::vector<MenuItem> items;
        std::string lf = toLowerStr(filter);
        bool filtering = !lf.empty();

        std::vector<size_t> order(savedSessions.size());
        for (size_t i = 0; i < savedSessions.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return savedSessions[a].folder < savedSessions[b].folder;
        });

        auto splitFolder = [](const std::string& folder) -> std::vector<std::string> {
            std::vector<std::string> parts;
            std::istringstream iss(folder);
            std::string seg;
            while (std::getline(iss, seg, '/')) {
                std::string t = trimStr(seg);
                if (!t.empty()) parts.push_back(t);
            }
            return parts;
        };

        std::set<std::string> emittedFolders;
        for (size_t idx : order) {
            const auto& s = savedSessions[idx];
            std::string badge = "[" + s.protocol + "]";
            std::string target;
            if (s.protocol == "SSH") {
                if (!s.totpSecret.empty()) badge += "[2FA]";
                if (!s.embeddedKeyId.empty()) badge += "[VaultKey]";
                else if (!s.keyPath.empty()) badge += "[Key]";
                target = (s.username.empty() ? std::string() : s.username + "@") + s.host + ":" + std::to_string(s.port);
            } else if (s.protocol == "Serial") {
                target = (s.portName.empty() ? "auto" : s.portName) + " @ " + std::to_string(s.baudRate);
            } else {
                target = "Local Shell";
            }
            if (s.autoLog) badge += "[Log]";

            std::string blob = toLowerStr(s.name + " " + s.folder + " " + target + " " + badge);
            if (filtering && blob.find(lf) == std::string::npos) {
                continue;
            }

            auto curFolders = splitFolder(s.folder);
            std::string accumPath;
            bool parentVisible = true;
            for (size_t d = 0; d < curFolders.size(); ++d) {
                accumPath = accumPath.empty() ? curFolders[d] : (accumPath + "/" + curFolders[d]);
                if (!parentVisible) break;
                bool isExp = filtering || (expandedFolders.count(accumPath) > 0);
                if (emittedFolders.insert(accumPath).second) {
                    items.push_back({curFolders[d], "", "Folder: " + accumPath + "  (Enter/Space/Right: expand, Left: collapse)", accumPath, static_cast<int>(d), -2, 0});
                }
                if (!isExp) {
                    parentVisible = false;
                }
            }
            if (parentVisible) {
                items.push_back({s.name, badge, badge + "  " + target, s.folder, static_cast<int>(curFolders.size()), 0, idx});
            }
        }

        items.push_back({"Actions", "", "", "", 0, -1, 0});
        auto addAction = [&](const std::string& label, const std::string& badge, const std::string& detail, int kind) {
            std::string blob = toLowerStr(label + " " + badge);
            if (lf.empty() || blob.find(lf) != std::string::npos) {
                items.push_back({label, badge, detail, "", 1, kind, 0});
            }
        };
        addAction("Local Shell ($SHELL)", "[LOCAL]", "Open local shell", 1);
        addAction("Quick SSH Connect...", "[SSH]", "Connect to a host without saving", 2);
        addAction("Quick UART / Serial Connect...", "[UART]", "Connect to a serial/UART port", 3);
        addAction("Import from SSH Config (~/.ssh/config)...", "[IMPORT]", "Browse & import hosts from ~/.ssh/config", 5);
        addAction("New Session...", "[NEW]", "Create a new saved session", 7);
        addAction("Embedded Key Vault...", "[VAULT]", "Import, passphrase, rename, or delete vault SSH keys (Ctrl+K)", 8);
        addAction("Session File Security / Password...", "[LOCK]", "Encrypt sessions file, change password, or decrypt to plain JSON", 10);
        addAction("Application Logs...", "[LOGS]", "View niceterm-cli application & SSH diagnostics log (Ctrl+G)", 9);
        addAction("Open / Switch Sessions File...", "[FILE]", "Browse or create a sessions.json file", 6);
        addAction("Quit", "[EXIT]", "Exit NiceTerm CLI", 4);

        std::vector<size_t> visible;
        for (size_t i = 0; i < items.size(); ++i) visible.push_back(i);

        auto isSelectable = [&](size_t visIdx) {
            return visIdx < visible.size() && items[visible[visIdx]].kind != -1;
        };
        if (visible.empty()) selected = 0;
        else {
            if (selected >= visible.size()) selected = visible.size() - 1;
            if (!isSelectable(selected)) {
                size_t nextSel = selected;
                while (nextSel < visible.size() && !isSelectable(nextSel)) ++nextSel;
                if (nextSel < visible.size()) selected = nextSel;
                else {
                    while (selected > 0 && !isSelectable(selected)) --selected;
                }
            }
        }

        int rows = 24, cols = 80;
        getTuiViewportSize(rows, cols);
        size_t maxVisible = static_cast<size_t>(std::max(5, rows - 9));
        if (selected < scrollOff) scrollOff = selected;
        if (selected >= scrollOff + maxVisible) scrollOff = selected - maxVisible + 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "\x1b[1;97m  NiceTerm CLI Workspace\x1b[0;37m  |  " << savedSessions.size() << " saved session(s)\x1b[0m\n";
        oss << "  \x1b[2mFile: " << sessionsPath << (isEncrypted ? " [Encrypted]" : " [Plain]") << "\x1b[0m\n";
        oss << "\x1b[1;36m==========================================================================\x1b[0m\n";
        oss << "  \x1b[33mEnter\x1b[0m: Open/Toggle  \x1b[33mCtrl+N\x1b[0m: New  \x1b[33mCtrl+E\x1b[0m: Edit  \x1b[33mCtrl+D\x1b[0m: Del  \x1b[33mCtrl+K\x1b[0m: Vault  \x1b[33mCtrl+G\x1b[0m: Logs  \x1b[33mCtrl+S\x1b[0m: Import  \x1b[33mCtrl+O\x1b[0m: File\n";
        if (!filter.empty()) oss << "  \x1b[33mFilter:\x1b[0m " << filter << "\n";
        if (!statusMsg.empty()) oss << "  \x1b[32m" << statusMsg << "\x1b[0m\n";
        oss << "\n";

        size_t endIdx = std::min(visible.size(), scrollOff + maxVisible);
        for (size_t i = scrollOff; i < endIdx; ++i) {
            const auto& item = items[visible[i]];
            std::string pad(static_cast<size_t>(item.indent * 2), ' ');
            bool active = (i == selected);
            if (item.kind == -1) {
                oss << "  " << pad << "\x1b[2m-- " << item.label << " --\x1b[0m\n";
            } else if (item.kind == -2) {
                bool isExp = filtering || (expandedFolders.count(item.folderPath) > 0);
                std::string arrow = isExp ? "v " : "> ";
                if (active) oss << "  " << pad << "\x1b[1;44;97m " << arrow << item.label << "/ \x1b[0m\n";
                else oss << "  " << pad << "\x1b[1;33m" << arrow << item.label << "/\x1b[0m\n";
            } else if (item.kind == 0) {
                if (active) oss << "  " << pad << "\x1b[1;44;97m * " << item.label << " \x1b[0m\n";
                else oss << "  " << pad << "  " << item.label << "\n";
            } else {
                if (active) oss << "  " << pad << "\x1b[1;44;97m > " << item.label << " \x1b[0m\n";
                else oss << "  " << pad << "  \x1b[36m" << item.label << "\x1b[0m\n";
            }
        }
        if (visible.size() > maxVisible) {
            oss << "  \x1b[2m(" << (selected + 1) << "/" << visible.size() << ")\x1b[0m\n";
        }
        if (!visible.empty() && isSelectable(selected)) {
            const auto& cur = items[visible[selected]];
            if (!cur.detail.empty()) {
                oss << "\n  \x1b[0;48;5;236;38;5;255m " << cur.detail << " \x1b[0m\n";
            }
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        int k = readTuiKey(raw);
        statusMsg.clear();
        if (k < 0) return cleanupAndExit(PickerAction::Quit);

        if (k == 1000) {
            size_t p = selected;
            while (p > 0) {
                --p;
                if (isSelectable(p)) { selected = p; break; }
            }
        } else if (k == 1001) {
            size_t p = selected + 1;
            while (p < visible.size() && !isSelectable(p)) ++p;
            if (p < visible.size()) selected = p;
        } else if (k == 1006) { // Right -> expand folder
            if (!visible.empty() && items[visible[selected]].kind == -2) {
                expandedFolders.insert(items[visible[selected]].folderPath);
            }
        } else if (k == 1005) { // Left -> collapse folder (or parent folder)
            if (!visible.empty()) {
                const auto& cur = items[visible[selected]];
                if (cur.kind == -2 && expandedFolders.count(cur.folderPath)) {
                    expandedFolders.erase(cur.folderPath);
                } else if (!cur.folderPath.empty()) {
                    std::string targetFolder = cur.folderPath;
                    if (cur.kind == -2) {
                        size_t sl = targetFolder.find_last_of('/');
                        targetFolder = (sl == std::string::npos) ? "" : targetFolder.substr(0, sl);
                    }
                    if (!targetFolder.empty()) {
                        expandedFolders.erase(targetFolder);
                        for (size_t vi = 0; vi < visible.size(); ++vi) {
                            if (items[visible[vi]].kind == -2 && items[visible[vi]].folderPath == targetFolder) {
                                selected = vi;
                                break;
                            }
                        }
                    }
                }
            }
        } else if (k == ' ' && filter.empty() && !visible.empty() && items[visible[selected]].kind == -2) {
            const std::string& fp = items[visible[selected]].folderPath;
            if (expandedFolders.count(fp)) expandedFolders.erase(fp);
            else expandedFolders.insert(fp);
        } else if (k == 14 || k == 1012) { // Ctrl+N or F3 -> New Session
            SessionConfig newCfg;
            if (runSessionEditorTui(newCfg, true, raw, sessionsPath)) {
                savedSessions.push_back(newCfg);
                if (saveSessionsFile(sessionsPath, passphrase, savedSessions)) {
                    statusMsg = "Saved new session: " + newCfg.name;
                }
            }
        } else if (k == 5 || k == 1011) { // Ctrl+E or F2 -> Edit Selected
            if (!visible.empty() && items[visible[selected]].kind == 0) {
                size_t idx = items[visible[selected]].sessionIdx;
                if (runSessionEditorTui(savedSessions[idx], false, raw, sessionsPath)) {
                    if (saveSessionsFile(sessionsPath, passphrase, savedSessions)) {
                        statusMsg = "Updated session: " + savedSessions[idx].name;
                    }
                }
            }
        } else if (k == 11) { // Ctrl+K -> Embedded Key Vault
            runKeyVaultTui(sessionsPath, passphrase, isEncrypted, savedSessions, raw);
        } else if (k == 7) { // Ctrl+G -> Application Logs
            runAppLogTui(raw);
        } else if (k == 4 || k == 1002) { // Ctrl+D or Del -> Delete Selected
            if (!visible.empty() && items[visible[selected]].kind == 0) {
                size_t idx = items[visible[selected]].sessionIdx;
                std::string ans = promptLineTui("Delete '" + savedSessions[idx].name + "'? (y/N)", "n");
                if (toLowerStr(ans) == "y" || toLowerStr(ans) == "yes") {
                    std::string removed = savedSessions[idx].name;
                    savedSessions.erase(savedSessions.begin() + static_cast<ptrdiff_t>(idx));
                    saveSessionsFile(sessionsPath, passphrase, savedSessions);
                    statusMsg = "Deleted: " + removed;
                }
            }
        } else if (k == 19 || k == 1013) { // Ctrl+S or F4 -> Import from ~/.ssh/config
            int added = runSshImportTui(savedSessions, raw, sessionsPath, passphrase, isEncrypted);
            if (added > 0) {
                saveSessionsFile(sessionsPath, passphrase, savedSessions);
                statusMsg = "Imported " + std::to_string(added) + " session(s).";
            }
        } else if (k == 15 || k == 1014) { // Ctrl+O or F5 -> Switch sessions.json file
            runSwitchSessionsFileTui(sessionsPath, passphrase, isEncrypted, savedSessions, raw);
            selected = 0;
        } else if (k == 0x1b) {
            if (!filter.empty()) { filter.clear(); selected = 0; }
            else return cleanupAndExit(PickerAction::Quit);
        } else if (k == 127 || k == '\b') {
            if (!filter.empty()) { filter.pop_back(); selected = 0; }
        } else if (k == 'q' && filter.empty()) {
            return cleanupAndExit(PickerAction::Quit);
        } else if (k == '\r' || k == '\n') {
            if (visible.empty()) continue;
            MenuItem picked = items[visible[selected]];
            if (picked.kind == -2) {
                if (expandedFolders.count(picked.folderPath)) expandedFolders.erase(picked.folderPath);
                else expandedFolders.insert(picked.folderPath);
                continue;
            }
            if (picked.kind == 5) {
                int added = runSshImportTui(savedSessions, raw, sessionsPath, passphrase, isEncrypted);
                if (added > 0) {
                    saveSessionsFile(sessionsPath, passphrase, savedSessions);
                    statusMsg = "Imported " + std::to_string(added) + " session(s).";
                }
                continue;
            }
            if (picked.kind == 6) {
                runSwitchSessionsFileTui(sessionsPath, passphrase, isEncrypted, savedSessions, raw);
                selected = 0;
                continue;
            }
            if (picked.kind == 7) {
                SessionConfig newCfg;
                if (runSessionEditorTui(newCfg, true, raw, sessionsPath)) {
                    savedSessions.push_back(newCfg);
                    if (saveSessionsFile(sessionsPath, passphrase, savedSessions)) {
                        statusMsg = "Saved new session: " + newCfg.name;
                    }
                }
                continue;
            }
            if (picked.kind == 8) {
                runKeyVaultTui(sessionsPath, passphrase, isEncrypted, savedSessions, raw);
                continue;
            }
            if (picked.kind == 9) {
                runAppLogTui(raw);
                continue;
            }
            if (picked.kind == 10) {
                statusMsg = runSessionFileSecurityTui(sessionsPath, passphrase, isEncrypted, savedSessions);
                continue;
            }
            cleanupAndExit(PickerAction::ConnectSession);
            if (picked.kind == 4) return PickerAction::Quit;
            if (picked.kind == 0) {
                outConfig = savedSessions[picked.sessionIdx];
                return PickerAction::ConnectSession;
            }
            if (picked.kind == 1) {
                outConfig = SessionConfig{};
                outConfig.protocol = "Local";
                outConfig.name = "Local Shell";
                return PickerAction::ConnectSession;
            }
            if (picked.kind == 2) {
                outConfig = SessionConfig{};
                outConfig.protocol = "SSH";
                outConfig.host = promptLineTui("SSH Host");
                if (outConfig.host.empty()) return PickerAction::Quit;
                outConfig.port = std::atoi(promptLineTui("SSH Port", "22").c_str());
                outConfig.username = promptLineTui("Username");
                outConfig.keyPath = promptLineTui("Private Key Path (optional)");
                outConfig.totpSecret = promptLineTui("2FA TOTP Secret (optional)", "", true);
                outConfig.authType = outConfig.keyPath.empty() ? "interactive" : "key";
                outConfig.name = outConfig.username.empty() ? outConfig.host : (outConfig.username + "@" + outConfig.host);
                tuiWrite(STDOUT_FILENO, "\x1b[?25h");
                return PickerAction::ConnectSession;
            }
            outConfig = SessionConfig{};
            outConfig.protocol = "Serial";
            outConfig.portName = promptLineTui("UART/Serial Device", "/dev/ttyUSB0");
            outConfig.baudRate = std::atoi(promptLineTui("Baud Rate", "115200").c_str());
            outConfig.name = "UART " + outConfig.portName;
            tuiWrite(STDOUT_FILENO, "\x1b[?25h");
            return PickerAction::ConnectSession;
        } else if (k >= 32 && k < 127) {
            filter.push_back(static_cast<char>(k));
            selected = 0;
        }
    }
}

} // namespace niceterm_cli
