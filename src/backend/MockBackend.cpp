#include "MockBackend.h"
#include <QDateTime>
#include <QTimer>

namespace NiceTerm {

MockBackend::MockBackend(QObject* parent) : ITerminalBackend(parent) {}

void MockBackend::connectSession(const SessionConfig& config) {
    m_config = config;
    m_connected = true;
    m_inputBuffer.clear();

    QTimer::singleShot(50, this, [this]() {
        emit connected();

        QByteArray banner;
        banner.append("\033[1;36m=========================================================\033[0m\r\n");
        banner.append("\033[1;32m  NiceTerm Connected (Mock Diagnostic Shell)\033[0m\r\n");
        banner.append(QString("  Host: %1:%2 | User: %3\r\n").arg(m_config.host).arg(m_config.port).arg(m_config.username.isEmpty() ? "admin" : m_config.username).toUtf8());
        banner.append("  Type 'help' for commands, or type any text to test echo.\r\n");
        banner.append("\033[1;36m=========================================================\033[0m\r\n\r\n");
        emit dataReceived(banner);
        sendPrompt();
    });
}

void MockBackend::disconnectSession() {
    if (m_connected) {
        m_connected = false;
        emit disconnected("Session closed by user.");
    }
}

void MockBackend::writeData(const QByteArray& data) {
    if (!m_connected) return;
    handleInput(data);
}

void MockBackend::resizePty(int rows, int cols) {
    m_rows = rows;
    m_cols = cols;
}

bool MockBackend::isConnected() const {
    return m_connected;
}

QString MockBackend::statusString() const {
    return m_connected ? "Mock Connected" : "Disconnected";
}

void MockBackend::sendPrompt() {
    QByteArray prompt;
    prompt.append("\033[1;33mniceterm\033[0m:\033[1;34m~\033[0m$ ");
    emit dataReceived(prompt);
}

void MockBackend::handleInput(const QByteArray& data) {
    for (char c : data) {
        if (c == '\r' || c == '\n') {
            emit dataReceived("\r\n");
            QString cmd = QString::fromUtf8(m_inputBuffer).trimmed();
            m_inputBuffer.clear();
            processCommand(cmd);
            sendPrompt();
        } else if (c == 127 || c == '\b') { // Backspace
            if (!m_inputBuffer.isEmpty()) {
                m_inputBuffer.chop(1);
                emit dataReceived("\b \b");
            }
        } else if (c == 3) { // Ctrl+C
            emit dataReceived("^C\r\n");
            m_inputBuffer.clear();
            sendPrompt();
        } else if (c >= 32 && c <= 126) {
            m_inputBuffer.append(c);
            QByteArray echo;
            echo.append(c);
            emit dataReceived(echo);
        }
    }
}

void MockBackend::processCommand(const QString& cmd) {
    if (cmd.isEmpty()) {
        return;
    }

    if (cmd == "help") {
        QByteArray help;
        help.append("Available commands:\r\n");
        help.append("  \033[1;32mhelp\033[0m       - Show this help message\r\n");
        help.append("  \033[1;32mcolors\033[0m     - Test 16 ANSI colors\r\n");
        help.append("  \033[1;32mdate\033[0m       - Show current timestamp\r\n");
        help.append("  \033[1;32muname -a\033[0m   - Show mock OS details\r\n");
        help.append("  \033[1;32mclear\033[0m      - Clear screen buffer\r\n");
        help.append("  \033[1;32mexit\033[0m       - Close session\r\n");
        emit dataReceived(help);
    } else if (cmd == "colors") {
        QByteArray c;
        c.append("Standard ANSI Colors:\r\n");
        for (int i = 30; i <= 37; ++i) {
            c.append(QString("\033[%1m[%1 Color]\033[0m ").arg(i).toUtf8());
        }
        c.append("\r\nBright ANSI Colors:\r\n");
        for (int i = 90; i <= 97; ++i) {
            c.append(QString("\033[%1m[%1 Bright]\033[0m ").arg(i).toUtf8());
        }
        c.append("\r\n");
        emit dataReceived(c);
    } else if (cmd == "date") {
        emit dataReceived(QDateTime::currentDateTime().toString("ddd MMM dd hh:mm:ss yyyy").toUtf8() + "\r\n");
    } else if (cmd == "uname -a") {
        emit dataReceived("Linux niceterm-host 6.12.0-generic #42-Ubuntu SMP PREEMPT_DYNAMIC x86_64 GNU/Linux\r\n");
    } else if (cmd == "clear") {
        emit dataReceived("\033[2J\033[H");
    } else if (cmd == "exit") {
        emit dataReceived("Logout.\r\n");
        disconnectSession();
    } else {
        emit dataReceived(QString("Command executed: %1\r\n").arg(cmd).toUtf8());
    }
}

} // namespace NiceTerm

