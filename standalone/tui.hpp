#pragma once

#include "session_store.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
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
    // Save cursor, set scroll region 1..(rows-1), restore cursor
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
        if (!cfg.keyPath.empty()) left += " [Key]";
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

inline std::string readLineWithPrompt(const std::string& prompt, const std::string& defVal = "") {
    std::cout << prompt;
    if (!defVal.empty()) std::cout << " [" << defVal << "]";
    std::cout << ": " << std::flush;
    std::string line;
    std::getline(std::cin, line);
    line = trimStr(line);
    return line.empty() ? defVal : line;
}

inline PickerAction runInteractivePicker(const std::vector<SessionConfig>& savedSessions,
                                         SessionConfig& outConfig) {
    struct MenuItem {
        std::string label;
        std::string badge;
        int kind; // 0 = saved session, 1 = local, 2 = quick ssh, 3 = quick uart, 4 = quit
        size_t sessionIdx = 0;
    };

    std::vector<MenuItem> items;
    for (size_t i = 0; i < savedSessions.size(); ++i) {
        const auto& s = savedSessions[i];
        std::string badge = "[" + s.protocol + "]";
        if (s.protocol == "SSH") {
            if (!s.totpSecret.empty()) badge += "[2FA]";
            if (!s.keyPath.empty()) badge += "[Key]";
        }
        std::string desc = s.name;
        if (!s.folder.empty()) desc = s.folder + " / " + desc;
        if (s.protocol == "SSH") {
            desc += " — " + (s.username.empty() ? std::string() : s.username + "@") + s.host + ":" + std::to_string(s.port);
        } else if (s.protocol == "Serial") {
            desc += " — " + s.portName + " @ " + std::to_string(s.baudRate);
        }
        items.push_back({desc, badge, 0, i});
    }
    items.push_back({"Local Shell ($SHELL)", "[LOCAL]", 1, 0});
    items.push_back({"Quick SSH Connect...", "[SSH]", 2, 0});
    items.push_back({"Quick UART / Serial Connect...", "[UART]", 3, 0});
    items.push_back({"Quit", "[EXIT]", 4, 0});

    struct termios orig {}, raw {};
    tcgetattr(STDIN_FILENO, &orig);
    raw = orig;
    raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    size_t selected = 0;
    std::string filter;
    bool chosen = false;

    auto getFiltered = [&]() -> std::vector<size_t> {
        std::vector<size_t> idxs;
        std::string lf = toLowerStr(filter);
        for (size_t i = 0; i < items.size(); ++i) {
            if (lf.empty() ||
                toLowerStr(items[i].label).find(lf) != std::string::npos ||
                toLowerStr(items[i].badge).find(lf) != std::string::npos) {
                idxs.push_back(i);
            }
        }
        return idxs;
    };

    tuiWrite(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l"); // alt screen + hide cursor

    while (!chosen) {
        auto visible = getFiltered();
        if (visible.empty()) selected = 0;
        else if (selected >= visible.size()) selected = visible.size() - 1;

        std::ostringstream oss;
        oss << "\x1b[2J\x1b[H";
        oss << "\x1b[1;36m=================================================================\x1b[0m\n";
        oss << "\x1b[1;97m  NiceTerm CLI  \x1b[0;37m|  Headless Server Terminal (SSH / 2FA / UART)\x1b[0m\n";
        oss << "\x1b[1;36m=================================================================\x1b[0m\n";
        oss << "  \x1b[2mUp/Down: Navigate  |  Enter: Connect  |  Type: Filter  |  q: Quit\x1b[0m\n";
        if (!filter.empty()) {
            oss << "  \x1b[33mFilter:\x1b[0m " << filter << "\n";
        }
        oss << "\n";

        for (size_t i = 0; i < visible.size(); ++i) {
            const auto& item = items[visible[i]];
            if (i == selected) {
                oss << "  \x1b[1;44;97m > " << item.badge << " " << item.label << " \x1b[0m\n";
            } else {
                oss << "    \x1b[36m" << item.badge << "\x1b[0m " << item.label << "\n";
            }
        }
        tuiWrite(STDOUT_FILENO, oss.str());

        char c = 0;
        if (::read(STDIN_FILENO, &c, 1) <= 0) break;

        if (c == '\r' || c == '\n') {
            if (!visible.empty()) chosen = true;
        } else if (c == 0x1b) { // Escape sequence
            char seq[2] = {0, 0};
            struct termios tmp = raw;
            tmp.c_cc[VMIN] = 0;
            tmp.c_cc[VTIME] = 1;
            tcsetattr(STDIN_FILENO, TCSANOW, &tmp);
            ssize_t n1 = ::read(STDIN_FILENO, &seq[0], 1);
            ssize_t n2 = (n1 > 0) ? ::read(STDIN_FILENO, &seq[1], 1) : 0;
            tcsetattr(STDIN_FILENO, TCSANOW, &raw);
            if (n1 == 0) {
                if (!filter.empty()) filter.clear();
                else { tcsetattr(STDIN_FILENO, TCSANOW, &orig); tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l"); return PickerAction::Quit; }
            } else if (n2 > 0 && seq[0] == '[') {
                if (seq[1] == 'A' && selected > 0) --selected;
                else if (seq[1] == 'B' && !visible.empty() && selected + 1 < visible.size()) ++selected;
            }
        } else if (c == 127 || c == '\b') {
            if (!filter.empty()) { filter.pop_back(); selected = 0; }
        } else if (c == 'q' && filter.empty()) {
            tcsetattr(STDIN_FILENO, TCSANOW, &orig);
            tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");
            return PickerAction::Quit;
        } else if (std::isprint(static_cast<unsigned char>(c))) {
            filter.push_back(c);
            selected = 0;
        }
    }

    auto visible = getFiltered();
    MenuItem picked = items[visible[selected]];

    tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    tuiWrite(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");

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
        outConfig.host = readLineWithPrompt("SSH Host");
        if (outConfig.host.empty()) return PickerAction::Quit;
        outConfig.port = std::atoi(readLineWithPrompt("SSH Port", "22").c_str());
        outConfig.username = readLineWithPrompt("Username");
        outConfig.keyPath = readLineWithPrompt("Private Key Path (optional)");
        outConfig.totpSecret = readLineWithPrompt("2FA TOTP Secret (optional)");
        outConfig.authType = outConfig.keyPath.empty() ? "interactive" : "key";
        outConfig.name = outConfig.username.empty() ? outConfig.host : (outConfig.username + "@" + outConfig.host);
        return PickerAction::ConnectSession;
    }
    // Quick UART
    outConfig = SessionConfig{};
    outConfig.protocol = "Serial";
    outConfig.portName = readLineWithPrompt("UART/Serial Device", "/dev/ttyUSB0");
    outConfig.baudRate = std::atoi(readLineWithPrompt("Baud Rate", "115200").c_str());
    outConfig.name = "UART " + outConfig.portName;
    return PickerAction::ConnectSession;
}

} // namespace niceterm_cli
