#include "crypto_totp.hpp"
#include "session_store.hpp"
#include "tui.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <pty.h>
#include <regex>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

using namespace niceterm_cli;

namespace {

struct termios g_origTermios {};
bool g_hasOrigTermios = false;
int g_sigwinchPipe[2] = {-1, -1};

void restoreTerminal() {
    if (g_hasOrigTermios) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
        g_hasOrigTermios = false;
    }
}

void enableRawMode() {
    if (!isatty(STDIN_FILENO)) return;
    if (tcgetattr(STDIN_FILENO, &g_origTermios) == 0) {
        g_hasOrigTermios = true;
        std::atexit(restoreTerminal);
        struct termios raw = g_origTermios;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
}

void queryTerminalSize(int& rows, int& cols) {
    struct winsize ws {};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        rows = ws.ws_row;
        cols = ws.ws_col;
    } else {
        rows = 24;
        cols = 80;
    }
}

void sigwinchHandler(int) {
    if (g_sigwinchPipe[1] >= 0) {
        char b = 1;
        ssize_t unused = ::write(g_sigwinchPipe[1], &b, 1);
        (void)unused;
    }
}

void writeAll(int fd, const char* data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = ::write(fd, data + off, len - off);
        if (n <= 0) break;
        off += static_cast<size_t>(n);
    }
}

speed_t baudToSpeed(int baud) {
    switch (baud) {
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
        case 460800: return B460800;
        case 921600: return B921600;
        default: return B115200;
    }
}

int openSerialPort(const SessionConfig& cfg) {
    int fd = ::open(cfg.portName.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;

    struct termios tty {};
    if (tcgetattr(fd, &tty) != 0) {
        ::close(fd);
        return -1;
    }

    speed_t spd = baudToSpeed(cfg.baudRate);
    cfsetispeed(&tty, spd);
    cfsetospeed(&tty, spd);
    cfmakeraw(&tty);

    tty.c_cflag &= ~static_cast<tcflag_t>(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS);
    tty.c_cflag |= CLOCAL | CREAD;
    if (cfg.dataBits == 5) tty.c_cflag |= CS5;
    else if (cfg.dataBits == 6) tty.c_cflag |= CS6;
    else if (cfg.dataBits == 7) tty.c_cflag |= CS7;
    else tty.c_cflag |= CS8;

    std::string par = toLowerStr(cfg.parity);
    if (par == "even") tty.c_cflag |= PARENB;
    else if (par == "odd") tty.c_cflag |= (PARENB | PARODD);

    if (cfg.stopBits == "2") tty.c_cflag |= CSTOPB;

    std::string flow = toLowerStr(cfg.flowControl);
    if (flow == "hardware") tty.c_cflag |= CRTSCTS;
    else if (flow == "software") tty.c_iflag |= (IXON | IXOFF);

    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 0;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

inline std::string quoteSshCfgVal(const std::string& v) {
    if (v.find_first_of(" \t\"") != std::string::npos) {
        std::string escaped = v;
        size_t p = 0;
        while ((p = escaped.find('"', p)) != std::string::npos) {
            escaped.replace(p, 1, "\\\"");
            p += 2;
        }
        return "\"" + escaped + "\"";
    }
    return v;
}

inline std::string sanitizeSshAlias(const std::string& name, int idx) {
    std::string out;
    for (char ch : name) {
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_') {
            out.push_back(ch);
        } else {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "jump_" + std::to_string(idx);
    return out;
}

bool resolveProxyJumpCli(const SessionConfig& targetCfg,
                         const std::vector<SessionConfig>& allSessions,
                         const std::string& sessionsPath,
                         const std::string& vaultPassphrase,
                         std::string& outTempConfigPath,
                         std::string& outJumpArg,
                         std::vector<std::string>& outTempFiles,
                         std::string& outError) {
    outTempConfigPath.clear();
    outJumpArg.clear();
    if (targetCfg.proxyType != "ProxyJump" || trimStr(targetCfg.proxyJump).empty()) return true;

    std::vector<std::string> configBlocks;
    std::vector<std::string> visitedIds;
    if (!targetCfg.id.empty()) visitedIds.push_back(targetCfg.id);
    int aliasCounter = 0;

    auto findSessionForHop = [&](const std::string& token) -> const SessionConfig* {
        std::string lt = toLowerStr(token);
        for (const auto& s : allSessions) {
            if (s.protocol == "SSH" && toLowerStr(s.name) == lt) return &s;
        }
        for (const auto& s : allSessions) {
            if (s.protocol != "SSH") continue;
            std::string uh = s.username.empty() ? s.host : (s.username + "@" + s.host);
            if (toLowerStr(s.host) == lt || toLowerStr(uh) == lt) return &s;
        }
        return nullptr;
    };

    std::function<bool(const std::string&, std::vector<std::string>&)> resolveHopList =
        [&](const std::string& rawList, std::vector<std::string>& outHops) -> bool {
            std::stringstream ss(rawList);
            std::string rawToken;
            while (std::getline(ss, rawToken, ',')) {
                std::string token = trimStr(rawToken);
                if (token.empty()) continue;
                const SessionConfig* match = findSessionForHop(token);
                if (!match) {
                    outHops.push_back(token);
                    continue;
                }
                if (!match->id.empty() &&
                    std::find(visitedIds.begin(), visitedIds.end(), match->id) != visitedIds.end()) {
                    outError = "Cyclic ProxyJump reference detected for session '" + match->name + "'.";
                    return false;
                }
                if (!match->id.empty()) visitedIds.push_back(match->id);

                std::string alias = sanitizeSshAlias(match->name, ++aliasCounter);
                std::ostringstream blk;
                blk << "Host " << alias << "\n"
                    << "    HostName " << match->host << "\n"
                    << "    Port " << (match->port > 0 ? match->port : 22) << "\n";
                if (!match->username.empty()) {
                    blk << "    User " << match->username << "\n";
                }
                if (!match->embeddedKeyId.empty()) {
                    EmbeddedKeyConfig ek = findCachedVaultKey(sessionsPath, match->embeddedKeyId);
                    std::string tmpKey, matErr;
                    if (!ek.isValid() || !materializeEmbeddedKey(ek, vaultPassphrase, tmpKey, &matErr)) {
                        ek.scrubSecrets();
                        outError = matErr.empty() ? ("Embedded SSH key for jump host '" + match->name + "' not found.") : matErr;
                        return false;
                    }
                    ek.scrubSecrets();
                    outTempFiles.push_back(tmpKey);
                    blk << "    IdentityFile " << quoteSshCfgVal(tmpKey) << "\n"
                        << "    IdentitiesOnly yes\n";
                } else if (!match->keyPath.empty()) {
                    blk << "    IdentityFile " << quoteSshCfgVal(match->keyPath) << "\n"
                        << "    IdentitiesOnly yes\n";
                }
                if (match->proxyType == "ProxyJump" && !trimStr(match->proxyJump).empty()) {
                    std::vector<std::string> nested;
                    if (!resolveHopList(match->proxyJump, nested)) return false;
                    if (!nested.empty()) {
                        blk << "    ProxyJump ";
                        for (size_t i = 0; i < nested.size(); ++i) {
                            if (i > 0) blk << ",";
                            blk << nested[i];
                        }
                        blk << "\n";
                    }
                } else if (match->proxyType == "ProxyCommand" && !trimStr(match->proxyCommand).empty()) {
                    blk << "    ProxyCommand " << match->proxyCommand << "\n";
                }
                if (match->keepaliveInterval > 0) blk << "    ServerAliveInterval " << match->keepaliveInterval << "\n";
                if (match->forwardAgent) blk << "    ForwardAgent yes\n";
                if (match->compression) blk << "    Compression yes\n";
                configBlocks.push_back(blk.str());
                outHops.push_back(alias);
            }
            return true;
        };

    std::vector<std::string> finalHops;
    if (!resolveHopList(targetCfg.proxyJump, finalHops)) return false;
    for (size_t i = 0; i < finalHops.size(); ++i) {
        if (i > 0) outJumpArg += ",";
        outJumpArg += finalHops[i];
    }

    if (!configBlocks.empty()) {
        std::ostringstream cfgContent;
        cfgContent << "# Ephemeral NiceTerm CLI ProxyJump configuration\n";
        for (const auto& b : configBlocks) cfgContent << b << "\n";
        if (!targetCfg.customConfigFile.empty()) {
            cfgContent << "Include " << quoteSshCfgVal(targetCfg.customConfigFile) << "\n";
        }
        if (!writeSecureTempFile("niceterm_cli_sshcfg", cfgContent.str(), outTempConfigPath)) {
            outError = "Failed to write temporary ProxyJump SSH config.";
            return false;
        }
        outTempFiles.push_back(outTempConfigPath);
    }
    return true;
}

std::vector<std::string> buildSshArgs(const SessionConfig& cfg,
                                      const std::vector<SessionConfig>& allSessions,
                                      const std::string& sessionsPath,
                                      const std::string& vaultPassphrase,
                                      std::vector<std::string>& outTempFiles,
                                      std::string& outKeyPassphrase,
                                      std::string& outError) {
    std::vector<std::string> args;
    args.push_back(cfg.sshBinary.empty() ? "ssh" : cfg.sshBinary);
    args.push_back("-tt");
    if (cfg.proxyType == "ProxyJump" && !cfg.proxyJump.empty()) {
        std::string tmpCfg, jumpArg;
        if (!resolveProxyJumpCli(cfg, allSessions, sessionsPath, vaultPassphrase,
                                 tmpCfg, jumpArg, outTempFiles, outError)) {
            return {};
        }
        if (!tmpCfg.empty()) {
            args.push_back("-F");
            args.push_back(tmpCfg);
        } else if (!cfg.customConfigFile.empty()) {
            args.push_back("-F");
            args.push_back(cfg.customConfigFile);
        }
        args.push_back("-J");
        args.push_back(jumpArg);
    } else {
        if (!cfg.customConfigFile.empty()) {
            args.push_back("-F");
            args.push_back(cfg.customConfigFile);
        }
        if (cfg.proxyType == "ProxyCommand" && !cfg.proxyCommand.empty()) {
            args.push_back("-o");
            args.push_back("ProxyCommand=" + cfg.proxyCommand);
        }
    }
    if (cfg.forwardAgent) args.push_back("-A");
    if (cfg.compression) args.push_back("-C");
    if (cfg.keepaliveInterval > 0) {
        args.push_back("-o");
        args.push_back("ServerAliveInterval=" + std::to_string(cfg.keepaliveInterval));
    }
    for (const auto& lf : cfg.localForwards) {
        args.push_back("-L");
        args.push_back(lf);
    }
    for (const auto& rf : cfg.remoteForwards) {
        args.push_back("-R");
        args.push_back(rf);
    }
    if (!cfg.dynamicForward.empty()) {
        args.push_back("-D");
        args.push_back(cfg.dynamicForward);
    }
    for (const auto& opt : cfg.extraOptions) {
        args.push_back("-o");
        args.push_back(opt);
    }
    if (cfg.port > 0 && cfg.port != 22) {
        args.push_back("-p");
        args.push_back(std::to_string(cfg.port));
    }
    if (!cfg.embeddedKeyId.empty()) {
        EmbeddedKeyConfig ek = findCachedVaultKey(sessionsPath, cfg.embeddedKeyId);
        std::string tmpKey, matErr;
        if (!ek.isValid() || !materializeEmbeddedKey(ek, vaultPassphrase, tmpKey, &matErr)) {
            ek.scrubSecrets();
            outError = matErr.empty() ? "Embedded SSH key not found in vault." : matErr;
            return {};
        }
        outKeyPassphrase = ek.keyPassphrase;
        ek.scrubSecrets();
        outTempFiles.push_back(tmpKey);
        args.push_back("-i");
        args.push_back(tmpKey);
        args.push_back("-o");
        args.push_back("IdentitiesOnly=yes");
    } else if (!cfg.keyPath.empty()) {
        args.push_back("-i");
        args.push_back(cfg.keyPath);
    }

    args.push_back("-o");
    args.push_back("KbdInteractiveAuthentication=yes");
    args.push_back("-o");
    args.push_back("ChallengeResponseAuthentication=yes");
    if (cfg.authType == "password") {
        args.push_back("-o");
        args.push_back("PreferredAuthentications=password,keyboard-interactive,publickey");
    } else if (cfg.authType == "key") {
        args.push_back("-o");
        args.push_back("PreferredAuthentications=publickey,keyboard-interactive,password");
    } else if (cfg.authType == "agent") {
        args.push_back("-o");
        args.push_back("PreferredAuthentications=publickey");
    } else {
        args.push_back("-o");
        args.push_back("PreferredAuthentications=keyboard-interactive,password,publickey");
    }
    args.push_back("-o");
    args.push_back("NumberOfPasswordPrompts=3");

    std::string target = cfg.username.empty() ? cfg.host : (cfg.username + "@" + cfg.host);
    if (!trimStr(cfg.initialCommand).empty()) {
        args.push_back("-t");
    }
    args.push_back(target);
    if (!trimStr(cfg.initialCommand).empty()) {
        args.push_back(trimStr(cfg.initialCommand));
    }
    return args;
}

pid_t spawnPtyCommand(const std::vector<std::string>& argvVec, int rows, int cols, int& masterFd) {
    struct winsize ws {};
    ws.ws_row = static_cast<unsigned short>(rows);
    ws.ws_col = static_cast<unsigned short>(cols);

    pid_t pid = forkpty(&masterFd, nullptr, nullptr, &ws);
    if (pid == 0) {
        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        std::string extraPathDir = portableDataDir();
        if (extraPathDir.empty()) extraPathDir = executableDir();
        if (!extraPathDir.empty()) {
            const char* curPath = std::getenv("PATH");
            std::string newPath = (curPath && curPath[0]) ? std::string(curPath) + ":" : "";
            newPath += extraPathDir + ":" + extraPathDir + "/bin";
            setenv("PATH", newPath.c_str(), 1);
        }
        std::vector<char*> cargs;
        cargs.reserve(argvVec.size() + 1);
        for (const auto& s : argvVec) cargs.push_back(const_cast<char*>(s.c_str()));
        cargs.push_back(nullptr);
        execvp(cargs[0], cargs.data());
        _exit(127);
    }
    return pid;
}

std::string formatSessionSummary(const SessionConfig& s) {
    std::ostringstream oss;
    if (!s.folder.empty()) oss << "[" << s.folder << "] ";
    oss << s.name << " (";
    if (s.protocol == "SSH") {
        if (!s.username.empty()) oss << s.username << "@";
        oss << s.host << ":" << s.port;
        if (!s.totpSecret.empty()) oss << " [2FA]";
        if (!s.keyPath.empty()) oss << " [Key]";
    } else if (s.protocol == "Serial") {
        oss << (s.portName.empty() ? "auto" : s.portName) << " @ " << s.baudRate;
    } else {
        oss << s.protocol;
    }
    oss << ")";
    return oss.str();
}

std::string readSecretWithPrompt(const std::string& label) {
    if (!isatty(STDIN_FILENO)) return "";
    struct termios oldt {}, newt {};
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    std::cerr << label << ": " << std::flush;
    std::string val;
    std::getline(std::cin, val);
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    std::cerr << "\n";
    return trimStr(val);
}

bool promptSessionEditor(SessionConfig& cfg, bool) {
    struct termios orig {}, raw {};
    tcgetattr(STDIN_FILENO, &orig);
    raw = orig;
    raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    tuiWrite(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l");
    bool ok = runSessionEditorTui(cfg, true, raw);
    tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");
    return ok;
}

std::string promptPassphrase() {
    if (!isatty(STDIN_FILENO)) return "";
    struct termios oldt {}, newt {};
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    std::cerr << "Sessions file passphrase: " << std::flush;
    std::string pass;
    std::getline(std::cin, pass);
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    std::cerr << "\n";
    return pass;
}

void mkdirP(const std::string& dir) {
    if (dir.empty()) return;
    std::string cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && cur.size() > 1) {
            mkdir(cur.c_str(), 0755);
        }
    }
    mkdir(cur.c_str(), 0755);
}

std::string resolveAutoLogPath(const SessionConfig& cfg) {
    std::string dir = cfg.logDirectory;
    if (dir.empty()) {
        const char* home = std::getenv("HOME");
        dir = (home ? std::string(home) : ".") + "/.niceterm/logs";
    }
    mkdirP(dir);
    std::string target = (cfg.protocol == "Serial") ? (cfg.portName.empty() ? "uart" : cfg.portName) :
                         (cfg.protocol == "Local") ? "localhost" : cfg.host;
    std::string fname = SessionLogger::generateFilename(cfg.logFileNamePattern, cfg.name, target);
    if (access(dir.c_str(), W_OK) != 0) {
        const char* tmp = std::getenv("TMPDIR");
        dir = (tmp && tmp[0]) ? std::string(tmp) : "/tmp";
    }
    return dir + "/" + fname;
}

LogMode parseLogModeStr(const std::string& m) {
    std::string l = toLowerStr(m);
    if (l == "raw") return LogMode::Raw;
    if (l == "timestamped") return LogMode::Timestamped;
    return LogMode::Plain;
}

void checkAndAutoRespondAuth(const std::string& chunk,
                             const SessionConfig& cfg,
                             const std::string& keyPassphrase,
                             int fd,
                             bool& authActive) {
    if (!authActive) return;

    std::string clean = SessionLogger::stripAnsi(chunk);
    static const std::regex twoFaRe(
        "(?:verification[\\s_-]*code|one[\\s-]*time[\\s_-]*(?:code|password|passcode)|onetime|otp(?:[\\s_-]*code)?|totp|2fa|two[\\s-]*factor|duo[\\s\\w]*passcode|enter[\\s\\w]*code|challenge[\\s_-]*code|security[\\s_-]*code)[^\\r\\n]*[:?]\\s*$",
        std::regex_constants::icase);
    static const std::regex passRe(
        "(?:(?:password|passphrase)(?:\\s+for\\s+[^:\\r\\n]+)?|[^:\\r\\n]*'s\\s+password)\\s*:\\s*$",
        std::regex_constants::icase);

    static std::time_t lastTwoFaTime = 0;
    static std::time_t lastPassTime = 0;
    std::time_t now = std::time(nullptr);

    if (!cfg.totpSecret.empty() && cfg.autoSubmit2Fa && std::regex_search(clean, twoFaRe)) {
        if (now - lastTwoFaTime >= 15) {
            std::string code = generateTotp(cfg.totpSecret);
            if (!code.empty()) {
                lastTwoFaTime = now;
                code += "\r";
                writeAll(fd, code.data(), code.size());
                return;
            }
        }
    }
    if (!keyPassphrase.empty() &&
        clean.find("passphrase") != std::string::npos &&
        std::regex_search(clean, passRe)) {
        if (now - lastPassTime >= 5) {
            lastPassTime = now;
            std::string kp = keyPassphrase + "\r";
            writeAll(fd, kp.data(), kp.size());
            secureZero(kp);
            return;
        }
    }
    if (!cfg.password.empty() && std::regex_search(clean, passRe)) {
        if (now - lastPassTime >= 5) {
            lastPassTime = now;
            std::string pw = cfg.password + "\r";
            writeAll(fd, pw.data(), pw.size());
            secureZero(pw);
        }
    }
}

void printHelp() {
    std::cout << "Usage: niceterm-cli [options]\n"
              << "Zero-Qt Headless Server Terminal Client (SSH Key, 2FA, UART/Serial, Logging)\n\n"
              << "Options:\n"
              << "  -h, --help                  Show this help\n"
              << "  -v, --version               Show version\n"
              << "  -s, --session <name_or_id>  Open a saved NiceTerm session\n"
              << "  --list-sessions             List saved NiceTerm sessions\n"
              << "  --vault                     Open Embedded SSH Key Vault manager\n"
              << "  --list-keys                 List Embedded SSH Key Vault entries\n"
              << "  --logs                      View application diagnostics log\n"
              << "  --import-ssh [path]         Import hosts from ~/.ssh/config into sessions.json\n"
              << "  --import-vault-keys         Also import referenced private keys to vault (with --import-ssh)\n"
              << "  --add-session               Interactively add & save a new session\n"
              << "  --delete-session <name|id>  Delete a saved session\n"
              << "  --init-sessions             Create a new sessions.json file\n"
              << "  --encrypt-sessions          Encrypt (or re-encrypt) sessions.json\n"
              << "  --decrypt-sessions          Save sessions.json as plain JSON\n"
              << "  --encrypt                   Encrypt when used with --init-sessions\n"
              << "  --sessions-file <path>      Path to sessions.json\n"
              << "  --passphrase <pass>         Passphrase for encrypted sessions.json\n"
              << "  --local                     Open local shell directly (skip picker)\n"
              << "  --serial <port>             Open UART/Serial port (e.g. /dev/ttyUSB0)\n"
              << "  --baud <rate>               UART baud rate (default: 115200)\n"
              << "  -H, --host <host>           SSH host or ~/.ssh/config alias\n"
              << "  -p, --port <port>           SSH port (default: 22)\n"
              << "  -u, --user <user>           SSH username\n"
              << "  -i, --key <path>            SSH private key path\n"
              << "  --auth <type>               SSH auth: interactive, key, password, agent\n"
              << "  --totp <secret>             Base32 TOTP secret for automatic 2FA\n"
              << "  --password <secret>         Password or key passphrase\n"
              << "  -c, --command <cmd>         Initial remote command or shell\n"
              << "  -l, --log <file>            Log session output to file\n"
              << "  --log-mode <mode>           Log mode: plain, raw, timestamped\n"
              << "  --no-append                 Overwrite log file instead of appending\n";
}

} // namespace

int main(int argc, char* argv[]) {
    bool hasHost = false, hasSession = false, listSessions = false, forceLocal = false, hasSerial = false;
    bool addSession = false, deleteSession = false, initSessions = false, encryptSessions = false, decryptSessions = false, encryptFlag = false;
    bool hasLog = false, noAppend = false, importSsh = false, importVaultKeys = false, openVault = false, listKeys = false, showLogs = false;
    std::string hostArg, sessionArg, deleteArg, sessionsFileArg, passphraseArg, serialArg, userArg, keyArg, authArg, totpArg, passArg, cmdArg, logArg, importSshPath;
    std::string logModeArg = "plain";
    int portArg = 22, baudArg = 115200;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto needVal = [&](const char* opt) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << opt << "\n";
                std::exit(1);
            }
            return argv[++i];
        };
        if (a == "-h" || a == "--help") { printHelp(); return 0; }
        else if (a == "-v" || a == "--version") { std::cout << "niceterm-cli 1.2.0 (zero-Qt)\n"; return 0; }
        else if (a == "-H" || a == "--host") { hasHost = true; hostArg = needVal(a.c_str()); }
        else if (a == "-s" || a == "--session") { hasSession = true; sessionArg = needVal(a.c_str()); }
        else if (a == "--list-sessions") { listSessions = true; }
        else if (a == "--vault") { openVault = true; }
        else if (a == "--list-keys") { listKeys = true; }
        else if (a == "--logs") { showLogs = true; }
        else if (a == "--import-ssh") {
            importSsh = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                importSshPath = argv[++i];
            }
        }
        else if (a == "--import-vault-keys") { importVaultKeys = true; }
        else if (a == "--add-session") { addSession = true; }
        else if (a == "--delete-session") { deleteSession = true; deleteArg = needVal(a.c_str()); }
        else if (a == "--init-sessions") { initSessions = true; }
        else if (a == "--encrypt-sessions") { encryptSessions = true; }
        else if (a == "--decrypt-sessions") { decryptSessions = true; }
        else if (a == "--encrypt") { encryptFlag = true; }
        else if (a == "--sessions-file") { sessionsFileArg = needVal(a.c_str()); }
        else if (a == "--passphrase") { passphraseArg = needVal(a.c_str()); }
        else if (a == "--local") { forceLocal = true; }
        else if (a == "--serial") { hasSerial = true; serialArg = needVal(a.c_str()); }
        else if (a == "--baud") { baudArg = std::atoi(needVal(a.c_str()).c_str()); }
        else if (a == "-p" || a == "--port") { portArg = std::atoi(needVal(a.c_str()).c_str()); }
        else if (a == "-u" || a == "--user") { userArg = needVal(a.c_str()); }
        else if (a == "-i" || a == "--key") { keyArg = needVal(a.c_str()); }
        else if (a == "--auth") { authArg = needVal(a.c_str()); }
        else if (a == "--totp") { totpArg = needVal(a.c_str()); }
        else if (a == "--password") { passArg = needVal(a.c_str()); }
        else if (a == "-c" || a == "--command") { cmdArg = needVal(a.c_str()); }
        else if (a == "-l" || a == "--log") { hasLog = true; logArg = needVal(a.c_str()); }
        else if (a == "--log-mode") { logModeArg = needVal(a.c_str()); }
        else if (a == "--no-append") { noAppend = true; }
        else {
            std::cerr << "Unknown option: " << a << "\n";
            return 1;
        }
    }

    std::string activeSessionsPath = sessionsFileArg.empty() ? defaultNiceTermSessionsPath() : sessionsFileArg;
    std::string activePassphrase = passphraseArg;
    bool activeEncrypted = false;

    auto loadSessionsHelper = [&](std::vector<SessionConfig>& out, bool quietIfMissing) -> bool {
        struct stat st {};
        if (stat(activeSessionsPath.c_str(), &st) != 0) {
            if (!quietIfMissing) std::cerr << "Sessions file not found: " << activeSessionsPath << "\n";
            return quietIfMissing;
        }
        activeEncrypted = isSessionsFileEncrypted(activeSessionsPath);
        if (activeEncrypted && activePassphrase.empty()) {
            const char* envP = std::getenv("NICETERM_FILE_PASSPHRASE");
            activePassphrase = (envP && envP[0]) ? std::string(envP) : promptPassphrase();
        }
        if (!loadSavedSessions(activeSessionsPath, activePassphrase, out)) {
            appLogWarn("Failed to load sessions from " + activeSessionsPath);
            std::cerr << "Failed to load/decrypt sessions from: " << activeSessionsPath << "\n";
            return false;
        }
        appLogInfo("Loaded " + std::to_string(out.size()) + " session(s), " +
                   std::to_string(getCachedVaultKeys(activeSessionsPath).size()) +
                   " vault key(s) from " + activeSessionsPath +
                   (activeEncrypted ? " [Encrypted]" : " [Plain]"));
        return true;
    };

    if (initSessions) {
        std::string pass = activePassphrase;
        if (encryptFlag && pass.empty() && isatty(STDIN_FILENO)) {
            pass = readSecretWithPrompt("New passphrase (empty for machine key)");
        }
        if (!saveSavedSessions(activeSessionsPath, pass, {}, encryptFlag)) {
            std::cerr << "Failed to create sessions file: " << activeSessionsPath << "\n";
            return 1;
        }
        std::cout << "Created " << (encryptFlag ? "encrypted" : "plain") << " sessions file: " << activeSessionsPath << "\n";
        return 0;
    }

    if (encryptSessions || decryptSessions) {
        std::vector<SessionConfig> sessions;
        if (!loadSessionsHelper(sessions, false)) return 1;
        if (encryptSessions) {
            std::string newPass = passphraseArg;
            if (newPass.empty() && isatty(STDIN_FILENO)) {
                newPass = readSecretWithPrompt("New passphrase (empty for machine key)");
            }
            if (!saveSavedSessions(activeSessionsPath, newPass, sessions, true)) {
                std::cerr << "Failed to encrypt: " << activeSessionsPath << "\n";
                return 1;
            }
            std::cout << "Encrypted: " << activeSessionsPath << "\n";
        } else {
            if (!saveSavedSessions(activeSessionsPath, "", sessions, false)) {
                std::cerr << "Failed to decrypt: " << activeSessionsPath << "\n";
                return 1;
            }
            std::cout << "Saved as plain JSON: " << activeSessionsPath << "\n";
        }
        return 0;
    }

    if (addSession) {
        std::vector<SessionConfig> sessions;
        loadSessionsHelper(sessions, true);
        SessionConfig newCfg;
        if (!promptSessionEditor(newCfg, false)) return 1;
        sessions.push_back(newCfg);
        if (!saveSavedSessions(activeSessionsPath, activePassphrase, sessions, activeEncrypted)) {
            std::cerr << "Failed to save: " << activeSessionsPath << "\n";
            return 1;
        }
        std::cout << "Saved session '" << newCfg.name << "' to " << activeSessionsPath << "\n";
        return 0;
    }

    if (deleteSession) {
        std::vector<SessionConfig> sessions;
        if (!loadSessionsHelper(sessions, false)) return 1;
        auto it = std::find_if(sessions.begin(), sessions.end(), [&](const SessionConfig& s) {
            return s.id == deleteArg || toLowerStr(s.name) == toLowerStr(deleteArg);
        });
        if (it == sessions.end()) {
            std::cerr << "Session not found: " << deleteArg << "\n";
            return 1;
        }
        std::string removedName = it->name;
        sessions.erase(it);
        if (!saveSavedSessions(activeSessionsPath, activePassphrase, sessions, activeEncrypted)) {
            std::cerr << "Failed to save: " << activeSessionsPath << "\n";
            return 1;
        }
        std::cout << "Deleted session '" << removedName << "' from " << activeSessionsPath << "\n";
        return 0;
    }

    if (importSsh) {
        std::vector<SessionConfig> sessions;
        loadSessionsHelper(sessions, true);
        if (importSshPath.empty()) {
            const char* home = std::getenv("HOME");
            importSshPath = (home ? std::string(home) : ".") + "/.ssh/config";
        }
        auto imported = parseSshConfigFile(importSshPath, "SSH Config");
        if (imported.empty()) {
            std::cerr << "No hosts found in: " << importSshPath << "\n";
            return 1;
        }
        if (importVaultKeys && activeEncrypted) {
            std::map<std::string, std::string> importedKeyMap;
            for (auto& cfg : imported) {
                if (cfg.keyPath.empty()) continue;
                if (importedKeyMap.find(cfg.keyPath) == importedKeyMap.end()) {
                    std::string newKeyId;
                    if (importKeyFileToVault(activeSessionsPath, activePassphrase, cfg.keyPath, "", newKeyId)) {
                        importedKeyMap[cfg.keyPath] = newKeyId;
                    } else {
                        importedKeyMap[cfg.keyPath] = "";
                    }
                }
                if (!importedKeyMap[cfg.keyPath].empty()) {
                    cfg.embeddedKeyId = importedKeyMap[cfg.keyPath];
                }
            }
        } else if (importVaultKeys && !activeEncrypted) {
            std::cerr << "Warning: --import-vault-keys ignored because sessions file is not encrypted.\n";
        }
        int count = upsertImportedSessions(sessions, imported, true);
        if (!saveSavedSessions(activeSessionsPath, activePassphrase, sessions, activeEncrypted)) {
            std::cerr << "Failed to save sessions to: " << activeSessionsPath << "\n";
            return 1;
        }
        appLogInfo("Imported/updated " + std::to_string(count) + " host(s) from " + importSshPath);
        std::cout << "Imported/updated " << count << " host(s) from " << importSshPath
                  << " into " << activeSessionsPath << "\n";
        return 0;
    }

    if (listSessions) {
        std::vector<SessionConfig> sessions;
        if (!loadSessionsHelper(sessions, false)) return 1;
        for (const auto& s : sessions) {
            std::cout << formatSessionSummary(s) << "  [id: " << s.id << "]\n";
        }
        return 0;
    }

    if (listKeys) {
        std::vector<SessionConfig> sessions;
        if (!loadSessionsHelper(sessions, false)) return 1;
        for (const auto& k : getCachedVaultKeys(activeSessionsPath)) {
            std::cout << k.name << " (" << k.keyType << ")  [id: " << k.id << "]\n";
        }
        return 0;
    }

    if (showLogs) {
        if (!isatty(STDIN_FILENO)) {
            for (const auto& line : readAppLogLines(200)) {
                std::cout << line << "\n";
            }
            return 0;
        }
        struct termios orig {}, raw {};
        tcgetattr(STDIN_FILENO, &orig);
        raw = orig;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        tuiWrite(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l");
        runAppLogTui(raw);
        tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");
        tcsetattr(STDIN_FILENO, TCSANOW, &orig);
        return 0;
    }

    if (openVault) {
        if (!isatty(STDIN_FILENO)) {
            std::cerr << "--vault requires an interactive terminal.\n";
            return 1;
        }
        std::vector<SessionConfig> sessions;
        if (!loadSessionsHelper(sessions, true)) return 1;
        struct termios orig {}, raw {};
        tcgetattr(STDIN_FILENO, &orig);
        raw = orig;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        tuiWrite(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l");
        runKeyVaultTui(activeSessionsPath, activePassphrase, activeEncrypted, sessions, raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &orig);
        tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");
        return 0;
    }

    SessionConfig cfg;
    std::vector<SessionConfig> allSavedSessions;
    if (hasSession) {
        if (!loadSessionsHelper(allSavedSessions, false)) return 1;
        bool found = false;
        for (const auto& s : allSavedSessions) {
            if (s.id == sessionArg || toLowerStr(s.name) == toLowerStr(sessionArg)) {
                cfg = s;
                found = true;
                break;
            }
        }
        if (!found) {
            std::cerr << "Session not found: " << sessionArg << "\n";
            return 1;
        }
    } else if (hasHost) {
        cfg.protocol = "SSH";
        cfg.host = hostArg;
        cfg.port = portArg;
        cfg.username = userArg;
        cfg.keyPath = keyArg;
        cfg.totpSecret = totpArg;
        cfg.password = passArg;
        cfg.initialCommand = cmdArg;
        cfg.authType = !authArg.empty() ? authArg : (!keyArg.empty() ? "key" : "interactive");
        cfg.name = cfg.username.empty() ? cfg.host : (cfg.username + "@" + cfg.host);
    } else if (hasSerial) {
        cfg.protocol = "Serial";
        cfg.portName = serialArg;
        cfg.baudRate = baudArg;
        cfg.name = "UART " + serialArg;
    } else if (forceLocal || !isatty(STDIN_FILENO)) {
        cfg.protocol = "Local";
        cfg.name = "Local Shell";
    } else {
        // Interactive arrow-key TUI session picker using NiceTerm's sessions.json
        if (!loadSessionsHelper(allSavedSessions, true)) {
            return 1;
        }
        if (runInteractivePicker(allSavedSessions, activeSessionsPath, activePassphrase, activeEncrypted, cfg) == PickerAction::Quit) {
            return 0;
        }
    }

    SessionLogger logger;
    std::string activeLogPath;
    LogMode activeLogMode = LogMode::Plain;
    bool activeLogAppend = true;

    if (hasLog) {
        activeLogPath = logArg;
        activeLogMode = parseLogModeStr(logModeArg);
        activeLogAppend = !noAppend;
        if (!logger.start(activeLogPath, activeLogMode, activeLogAppend)) {
            std::cerr << "Failed to open log file: " << activeLogPath << "\n";
        }
    } else if (cfg.autoLog) {
        activeLogPath = resolveAutoLogPath(cfg);
        activeLogMode = parseLogModeStr(cfg.logMode);
        activeLogAppend = cfg.logAppend;
        logger.start(activeLogPath, activeLogMode, activeLogAppend);
    }

    int backendFd = -1;
    pid_t childPid = -1;
    bool isPty = false;

    int rows = 24, cols = 80;
    queryTerminalSize(rows, cols);
    const bool useStatusBar = isatty(STDOUT_FILENO) && rows >= 4;
    const int ptyRows = useStatusBar ? (rows - 1) : rows;

    std::vector<std::string> tempFilesToClean;
    std::string activeKeyPassphrase;
    auto cleanupTemps = [&]() {
        for (const auto& f : tempFilesToClean) cleanupSecureTempFile(f);
        tempFilesToClean.clear();
        secureZero(activeKeyPassphrase);
    };

    if (cfg.protocol == "Serial") {
        backendFd = openSerialPort(cfg);
        if (backendFd < 0) {
            appLogWarn("Failed to open Serial port: " + cfg.portName + " (" + std::to_string(cfg.baudRate) + " baud)");
            std::cerr << "Failed to open UART/Serial port: " << cfg.portName << "\n";
            cleanupTemps();
            return 1;
        }
        appLogInfo("Opened Serial port: " + cfg.portName + " (" + std::to_string(cfg.baudRate) + " baud)");
    } else if (cfg.protocol == "Local") {
        const char* sh = std::getenv("SHELL");
        std::vector<std::string> args = {sh && sh[0] ? std::string(sh) : "/bin/sh", "-l"};
        appLogInfo("Starting Local shell: " + args[0]);
        childPid = spawnPtyCommand(args, ptyRows, cols, backendFd);
        isPty = true;
    } else {
        std::string sshErr;
        auto args = buildSshArgs(cfg, allSavedSessions, activeSessionsPath, activePassphrase,
                                 tempFilesToClean, activeKeyPassphrase, sshErr);
        if (args.empty()) {
            appLogWarn("Failed to prepare SSH session '" + cfg.name + "': " + (sshErr.empty() ? "unknown error" : sshErr));
            std::cerr << (sshErr.empty() ? "Failed to prepare SSH session." : sshErr) << "\n";
            cleanupTemps();
            return 1;
        }
        std::ostringstream cmdOss;
        for (size_t ai = 0; ai < args.size(); ++ai) {
            if (ai > 0) cmdOss << ' ';
            cmdOss << args[ai];
        }
        appLogInfo("Connecting '" + cfg.name + "' | Proxy=" + cfg.proxyType +
                   (cfg.proxyJump.empty() ? "" : ("(" + cfg.proxyJump + ")")) +
                   " | Command: " + cmdOss.str());
        childPid = spawnPtyCommand(args, ptyRows, cols, backendFd);
        isPty = true;
    }

    if (backendFd < 0 || (isPty && childPid < 0)) {
        std::cerr << "Failed to start session.\n";
        cleanupTemps();
        return 1;
    }

    enableRawMode();
    if (useStatusBar) {
        setScrollRegion(rows);
        drawStatusBar(rows, cols, cfg, logger);
    }

    if (isPty && ::pipe(g_sigwinchPipe) == 0) {
        std::signal(SIGWINCH, sigwinchHandler);
    }

    bool escapePending = false;
    bool running = true;
    bool authActive = true;
    std::time_t sessionStartTime = std::time(nullptr);

    while (running) {
        struct pollfd fds[3];
        nfds_t nfds = 0;

        int stdinIdx = -1, backendIdx = -1, winchIdx = -1;
        if (isatty(STDIN_FILENO)) {
            stdinIdx = static_cast<int>(nfds);
            fds[nfds++] = {STDIN_FILENO, POLLIN, 0};
        }
        backendIdx = static_cast<int>(nfds);
        fds[nfds++] = {backendFd, POLLIN, 0};
        if (g_sigwinchPipe[0] >= 0) {
            winchIdx = static_cast<int>(nfds);
            fds[nfds++] = {g_sigwinchPipe[0], POLLIN, 0};
        }

        int ret = ::poll(fds, nfds, -1);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (winchIdx >= 0 && (fds[winchIdx].revents & POLLIN)) {
            char buf[64];
            ssize_t unused = ::read(g_sigwinchPipe[0], buf, sizeof(buf));
            (void)unused;
            queryTerminalSize(rows, cols);
            int pRows = (useStatusBar && rows >= 4) ? (rows - 1) : rows;
            struct winsize ws { static_cast<unsigned short>(pRows), static_cast<unsigned short>(cols), 0, 0 };
            ioctl(backendFd, TIOCSWINSZ, &ws);
            if (useStatusBar && rows >= 4) {
                setScrollRegion(rows);
                drawStatusBar(rows, cols, cfg, logger);
            }
        }

        if (stdinIdx >= 0 && (fds[stdinIdx].revents & POLLIN)) {
            char buf[4096];
            ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
            if (n <= 0) {
                running = false;
            } else {
                for (ssize_t i = 0; i < n; ++i) {
                    unsigned char ch = static_cast<unsigned char>(buf[i]);
                    if (escapePending) {
                        escapePending = false;
                        if (ch == 0x1d) {
                            char lit = 0x1d;
                            writeAll(backendFd, &lit, 1);
                        } else if (ch == 'l' || ch == 'L') {
                            if (logger.isActive()) {
                                logger.stop();
                            } else {
                                if (!hasLog) activeLogPath = resolveAutoLogPath(cfg);
                                if (!logger.start(activeLogPath, activeLogMode, activeLogAppend)) {
                                    std::string fallback = "/tmp/" + SessionLogger::generateFilename(cfg.logFileNamePattern, cfg.name, "session");
                                    if (logger.start(fallback, activeLogMode, activeLogAppend)) {
                                        activeLogPath = fallback;
                                    }
                                }
                            }
                        } else if (ch == 'p' || ch == 'P') {
                            if (logger.isActive()) {
                                if (logger.isPaused()) logger.resume();
                                else logger.pause();
                            }
                        } else if (ch == 'r' || ch == 'R') {
                            queryTerminalSize(rows, cols);
                            if (useStatusBar) setScrollRegion(rows);
                        } else if (ch == 'q' || ch == 'Q') {
                            running = false;
                            break;
                        }
                        if (useStatusBar) {
                            drawStatusBar(rows, cols, cfg, logger);
                        }
                        continue;
                    }
                    if (ch == 0x1d) {
                        escapePending = true;
                        if (useStatusBar) {
                            std::string bar = " [MENU]  l: Toggle Log  |  p: Pause/Resume Log  |  r: Redraw  |  q: Disconnect  |  Ctrl+]: Literal ";
                            int pad = std::max(0, cols - static_cast<int>(bar.size()));
                            std::ostringstream oss;
                            oss << "\x1b" << "7"
                                << "\x1b[" << rows << ";1H"
                                << "\x1b[0;43;30m" << bar.substr(0, static_cast<size_t>(cols))
                                << std::string(static_cast<size_t>(pad), ' ')
                                << "\x1b[0m"
                                << "\x1b" << "8";
                            tuiWrite(STDOUT_FILENO, oss.str());
                        } else {
                            const char* msg = "\r\n[niceterm-cli Ctrl+]] l:toggle log | p:pause/resume | q:quit | Ctrl+]:literal\r\n";
                            writeAll(STDERR_FILENO, msg, std::strlen(msg));
                        }
                        continue;
                    }
                    if (std::time(nullptr) - sessionStartTime > 30) {
                        authActive = false;
                    }
                    writeAll(backendFd, reinterpret_cast<const char*>(&ch), 1);
                }
            }
        }

        if (backendIdx >= 0 && (fds[backendIdx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char buf[4096];
            ssize_t n = ::read(backendFd, buf, sizeof(buf));
            if (n > 0) {
                writeAll(STDOUT_FILENO, buf, static_cast<size_t>(n));
                if (logger.isActive()) logger.log(buf, static_cast<size_t>(n));
                std::string chunk(buf, static_cast<size_t>(n));
                if (useStatusBar && !escapePending &&
                    (chunk.find("\x1b[2J") != std::string::npos ||
                     chunk.find("\x1b[3J") != std::string::npos ||
                     chunk.find("\x1b[r") != std::string::npos ||
                     chunk.find("\x1b" "c") != std::string::npos ||
                     chunk.find("\x1b[?1049") != std::string::npos)) {
                    setScrollRegion(rows);
                    drawStatusBar(rows, cols, cfg, logger);
                }
                if (cfg.protocol == "SSH") {
                    if (authActive && (std::time(nullptr) - sessionStartTime > 30)) {
                        authActive = false;
                    }
                    checkAndAutoRespondAuth(chunk, cfg, activeKeyPassphrase, backendFd, authActive);
                }
            } else if (n == 0 || (fds[backendIdx].revents & (POLLHUP | POLLERR))) {
                running = false;
            }
        }
    }

    logger.stop();
    if (useStatusBar) {
        resetScrollRegion(rows);
    }
    restoreTerminal();
    ::close(backendFd);
    if (g_sigwinchPipe[0] >= 0) ::close(g_sigwinchPipe[0]);
    if (g_sigwinchPipe[1] >= 0) ::close(g_sigwinchPipe[1]);
    if (childPid > 0) {
        int status = 0;
        waitpid(childPid, &status, WNOHANG);
    }
    appLogInfo("Session ended: " + cfg.name + " (" + cfg.protocol + ")");
    cleanupTemps();
    return 0;
}
