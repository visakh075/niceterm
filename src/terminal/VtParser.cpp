#include "VtParser.h"
#include <algorithm>

namespace NiceTerm {

VtParser::VtParser(int rows, int cols, QObject* parent)
    : QObject(parent), m_rows(rows), m_cols(cols), m_bottomMargin(rows - 1)
{
    setColorScheme(m_colorScheme);
    m_screen.resize(m_rows);
    m_altScreen.resize(m_rows);
    for (int i = 0; i < m_rows; ++i) {
        m_screen[i] = createEmptyLine();
        m_altScreen[i] = createEmptyLine();
    }
}

TerminalLine VtParser::createEmptyLine() const {
    TerminalLine line(m_cols);
    for (int i = 0; i < m_cols; ++i) {
        line[i] = m_defaultCell;
    }
    return line;
}

void VtParser::setColorScheme(const QString& schemeName) {
    QRgb oldDefaultFg = m_defaultCell.fgColor;
    QRgb oldDefaultBg = m_defaultCell.bgColor;

    m_colorScheme = schemeName;
    m_defaultCell.codepoint = ' ';
    m_defaultCell.fgColor = AnsiPalette::getDefaultFg(schemeName);
    m_defaultCell.bgColor = AnsiPalette::getDefaultBg(schemeName);
    m_defaultCell.attributes = Attr_None;

    if (m_currentCell.fgColor == oldDefaultFg) {
        m_currentCell.fgColor = m_defaultCell.fgColor;
    }
    if (m_currentCell.bgColor == oldDefaultBg) {
        m_currentCell.bgColor = m_defaultCell.bgColor;
    }

    auto remapLines = [&](auto& lines) {
        for (auto& line : lines) {
            for (auto& cell : line) {
                if (cell.fgColor == oldDefaultFg) {
                    cell.fgColor = m_defaultCell.fgColor;
                }
                if (cell.bgColor == oldDefaultBg) {
                    cell.bgColor = m_defaultCell.bgColor;
                }
            }
        }
    };
    remapLines(m_screen);
    remapLines(m_altScreen);
    remapLines(m_scrollback);
}

void VtParser::resize(int rows, int cols) {
    if (rows <= 0 || cols <= 0) return;
    if (rows == m_rows && cols == m_cols) return;

    m_rows = rows;
    m_cols = cols;
    m_topMargin = 0;
    m_bottomMargin = m_rows - 1;

    auto resizeBuffer = [this](QVector<TerminalLine>& buffer) {
        int oldRows = buffer.size();
        buffer.resize(m_rows);
        for (int i = 0; i < m_rows; ++i) {
            int oldCols = (i < oldRows) ? buffer[i].size() : 0;
            if (oldCols != m_cols) {
                buffer[i].resize(m_cols);
                for (int c = oldCols; c < m_cols; ++c) {
                    buffer[i][c] = m_defaultCell;
                }
            }
        }
    };

    resizeBuffer(m_screen);
    resizeBuffer(m_altScreen);
    clampCursor();
    emit screenUpdated();
}

void VtParser::clampCursor() {
    if (m_cursorRow < 0) m_cursorRow = 0;
    if (m_cursorRow >= m_rows) m_cursorRow = m_rows - 1;
    if (m_cursorCol < 0) m_cursorCol = 0;
    if (m_cursorCol >= m_cols) m_cursorCol = m_cols - 1;
}

void VtParser::clear() {
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    for (int i = 0; i < m_rows; ++i) {
        active[i] = createEmptyLine();
    }
    m_cursorRow = 0;
    m_cursorCol = 0;
    emit screenUpdated();
}

void VtParser::clearScrollback() {
    m_scrollback.clear();
    emit screenUpdated();
}

const TerminalLine& VtParser::getScreenLine(int row) const {
    const QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    if (row >= 0 && row < active.size()) {
        return active[row];
    }
    static TerminalLine s_empty;
    return s_empty;
}

const TerminalLine& VtParser::getScrollbackLine(int index) const {
    if (index >= 0 && index < static_cast<int>(m_scrollback.size())) {
        return m_scrollback[index];
    }
    static TerminalLine s_empty;
    return s_empty;
}

void VtParser::feed(const QByteArray& data) {
    const int len = data.size();
    if (len == 0) return;

    const char* raw = data.constData();
    int i = 0;

    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;

    while (i < len) {
        // Fast-path: batch contiguous printable ASCII characters in State_Normal
        if (m_state == State_Normal && m_utf8BytesRemaining == 0 && !m_decLineDrawing) {
            quint8 b = static_cast<quint8>(raw[i]);
            if (b >= 32 && b < 127) {
                if (m_cursorCol >= m_cols) {
                    if (m_autoWrap) {
                        m_cursorCol = 0;
                        newLine();
                    } else {
                        m_cursorCol = m_cols - 1;
                    }
                }

                TerminalCell& cell = active[m_cursorRow][m_cursorCol];
                cell = m_currentCell;
                cell.codepoint = b;
                cell.width = 1;
                m_lastPrintedChar = b;
                if (m_autoWrap || m_cursorCol < m_cols - 1) {
                    m_cursorCol++;
                }
                i++;
                continue;
            }
        }

        // Standard byte / UTF-8 state machine
        processUtf8Byte(static_cast<quint8>(raw[i]));
        i++;
    }

    emit screenUpdated();
}

void VtParser::processUtf8Byte(quint8 byte) {
    if (m_state != State_Normal) {
        // Inside an escape sequence (CSI, OSC), bytes are ASCII controls/parameters
        m_utf8BytesRemaining = 0;
        processByte(byte);
        return;
    }

    // ASCII fast-path (0..127)
    if (byte < 0x80) {
        m_utf8BytesRemaining = 0;
        processByte(byte);
        return;
    }

    // Continuation byte: 10xxxxxx
    if ((byte & 0xC0) == 0x80) {
        if (m_utf8BytesRemaining > 0) {
            m_utf8Codepoint = (m_utf8Codepoint << 6) | (byte & 0x3F);
            m_utf8BytesRemaining--;
            if (m_utf8BytesRemaining == 0) {
                insertChar(m_utf8Codepoint);
            }
        }
        return;
    }

    // Lead bytes
    if ((byte & 0xE0) == 0xC0) { // 2-byte sequence
        m_utf8Codepoint = byte & 0x1F;
        m_utf8BytesRemaining = 1;
    } else if ((byte & 0xF0) == 0xE0) { // 3-byte sequence
        m_utf8Codepoint = byte & 0x0F;
        m_utf8BytesRemaining = 2;
    } else if ((byte & 0xF8) == 0xF0) { // 4-byte sequence
        m_utf8Codepoint = byte & 0x07;
        m_utf8BytesRemaining = 3;
    } else {
        // Invalid UTF-8 lead byte
        m_utf8BytesRemaining = 0;
    }
}

void VtParser::processByte(quint8 byte) {
    // Immediate cancellation characters (ECMA-48)
    if (byte == 0x18 || byte == 0x1A) { // CAN (0x18), SUB (0x1A)
        m_state = State_Normal;
        m_utf8BytesRemaining = 0;
        return;
    }

    // ESC interrupts non-OSC sequences
    if (byte == 0x1B && m_state != State_Osc) {
        m_state = State_Escape;
        return;
    }

    switch (m_state) {
    case State_Normal:
        if (byte == 0x1B) { // ESC
            m_state = State_Escape;
        } else if (byte == '\r') {
            carriageReturn();
        } else if (byte == '\n' || byte == 0x0B || byte == 0x0C) { // LF, VT, FF
            newLine();
        } else if (byte == '\b' || byte == 0x7F) {
            backspace();
        } else if (byte == '\t') {
            tab();
        } else if (byte == '\a') {
            emit bellTriggered();
        } else if (byte == 0x0E) { // SO (Shift Out): Alternate character set
            m_decLineDrawing = true;
        } else if (byte == 0x0F) { // SI (Shift In): Standard character set
            m_decLineDrawing = false;
        } else if (byte >= 32 && byte < 127) {
            insertChar(static_cast<char32_t>(byte));
        }
        break;

    case State_Escape:
        if (byte == '[') {
            m_state = State_Csi;
            m_csiParamCount = 0;
            m_csiPrefix = '\0';
            m_csiIntermediate = '\0';
            m_currentParam = 0;
            m_hasParam = false;
        } else if (byte == ']') {
            m_state = State_Osc;
            m_oscBuffer.clear();
        } else if (byte == '(' || byte == ')' || byte == '*' || byte == '+' ||
                   byte == '-' || byte == '.' || byte == '/' || byte == '#' || byte == '%') {
            m_escapePrefix = static_cast<char>(byte);
            m_state = State_Escape_2;
        } else if (byte == 'P' || byte == '_' || byte == '^') {
            // DCS (Device Control String), APC (Application Program Command), PM (Privacy Message)
            m_state = State_Dcs;
            m_dcsBytesCount = 0;
        } else if (byte == '\\') { // ST (String Terminator)
            m_state = State_Normal;
        } else if (byte == '7') { // DECSC: Save cursor
            m_savedCursorRow = m_cursorRow;
            m_savedCursorCol = m_cursorCol;
            m_state = State_Normal;
        } else if (byte == '8') { // DECRC: Restore cursor
            m_cursorRow = m_savedCursorRow;
            m_cursorCol = m_savedCursorCol;
            clampCursor();
            m_state = State_Normal;
        } else if (byte == 'M') { // RI: Reverse Index
            reverseIndex();
            m_state = State_Normal;
        } else if (byte == 'D') { // IND: Index
            newLine();
            m_state = State_Normal;
        } else if (byte == 'E') { // NEL: Next Line
            carriageReturn();
            newLine();
            m_state = State_Normal;
        } else if (byte == 'H') { // HTS: Horizontal Tab Set
            m_state = State_Normal;
        } else if (byte == '=' || byte == '>') { // DECKPAM / DECKPNM: Keypad modes
            m_state = State_Normal;
        } else if (byte == 'c') { // RIS: Reset initial state
            clear();
            m_currentCell = m_defaultCell;
            m_decLineDrawing = false;
            m_cursorKeysApplicationMode = false;
            m_mouseTracking = MouseTrackingMode::None;
            m_mouseFormat = MouseFormat::LegacyX10;
            m_focusReporting = false;
            m_alternateScroll = true;
            emit mouseTrackingChanged(m_mouseTracking);
            m_state = State_Normal;
        } else {
            m_state = State_Normal;
        }
        break;

    case State_Escape_2:
        if (m_escapePrefix == '(' || m_escapePrefix == ')') {
            if (byte == '0') {
                m_decLineDrawing = true;
            } else if (byte == 'B' || byte == 'A') {
                m_decLineDrawing = false;
            }
        }
        m_state = State_Normal;
        break;

    case State_Dcs:
        m_dcsBytesCount++;
        if (byte == 0x07 || byte == '\\' || m_dcsBytesCount > 1024) {
            m_state = State_Normal;
            m_dcsBytesCount = 0;
        } else if (byte == 0x1B) {
            m_state = State_Escape;
        }
        break;

    case State_Csi:
        if (byte >= '0' && byte <= '9') {
            m_currentParam = m_currentParam * 10 + (byte - '0');
            m_hasParam = true;
        } else if (byte == ';') {
            if (m_csiParamCount < MAX_CSI_PARAMS) {
                m_csiParams[m_csiParamCount++] = m_hasParam ? m_currentParam : 0;
            }
            m_currentParam = 0;
            m_hasParam = false;
        } else if (byte >= 0x3C && byte <= 0x3F) { // '?' '>' '<' '='
            m_csiPrefix = static_cast<char>(byte);
        } else if (byte >= 0x20 && byte <= 0x2F) { // Intermediate bytes, e.g. space (0x20)
            if (m_hasParam && m_csiParamCount < MAX_CSI_PARAMS) {
                m_csiParams[m_csiParamCount++] = m_currentParam;
                m_currentParam = 0;
                m_hasParam = false;
            }
            m_csiIntermediate = static_cast<char>(byte);
        } else if (byte >= 0x40 && byte <= 0x7E) {
            if (m_hasParam && m_csiParamCount < MAX_CSI_PARAMS) {
                m_csiParams[m_csiParamCount++] = m_currentParam;
            }
            handleCsiCommand(static_cast<char>(byte));
            m_state = State_Normal;
        } else {
            m_state = State_Normal;
        }
        break;

    case State_Osc:
        if (byte == 0x07) { // BEL ends OSC
            handleOsc();
            m_state = State_Normal;
        } else if (byte == 0x1B) { // ESC ends OSC (or ST)
            handleOsc();
            m_state = State_Escape;
        } else if (m_oscBuffer.size() < 4096) {
            m_oscBuffer.append(static_cast<char>(byte));
        } else {
            // Drop oversized OSC buffer to prevent hanging
            m_oscBuffer.clear();
            m_state = State_Normal;
        }
        break;
    }
}

void VtParser::handleOsc() {
    if (m_oscBuffer.isEmpty()) return;

    const char* data = m_oscBuffer.constData();
    int size = m_oscBuffer.size();

    int semi = -1;
    for (int i = 0; i < size; ++i) {
        if (data[i] == ';') {
            semi = i;
            break;
        }
    }

    int code = 0;
    int codeEnd = (semi >= 0) ? semi : size;
    for (int i = 0; i < codeEnd; ++i) {
        if (data[i] >= '0' && data[i] <= '9') {
            code = code * 10 + (data[i] - '0');
        }
    }

    switch (code) {
    case 0: // Set icon name and window title
    case 2: // Set window title
        if (semi >= 0 && semi + 1 < size) {
            QString title = QString::fromUtf8(data + semi + 1, size - semi - 1);
            emit titleChanged(title);
        }
        break;
    case 7: { // Current working directory notification: OSC 7 ; file://hostname/path
        if (semi >= 0 && semi + 1 < size) {
            QByteArray pathBytes(data + semi + 1, size - semi - 1);
            QString path = QString::fromUtf8(pathBytes);
            if (path.startsWith("file://")) {
                int thirdSlash = path.indexOf('/', 7);
                if (thirdSlash != -1) {
                    path = path.mid(thirdSlash);
                } else {
                    path = path.mid(7);
                }
            }
            m_currentDirectory = path;
            emit currentDirectoryChanged(path);
        }
        break;
    }
    case 52: { // Clipboard write: OSC 52 ; Pc ; <base64>
        if (semi >= 0 && semi + 1 < size) {
            QByteArray payload(data + semi + 1, size - semi - 1);
            int nextSemi = payload.indexOf(';');
            QByteArray b64 = (nextSemi != -1) ? payload.mid(nextSemi + 1) : payload;
            if (b64 != "?") {
                QByteArray decoded = QByteArray::fromBase64(b64);
                QString text = QString::fromUtf8(decoded);
                emit clipboardWriteRequested(text);
            }
        }
        break;
    }
    case 8:   // Hyperlinks (absorbed with 0 allocations)
    case 133: // Semantic Shell Integration A..D (absorbed with 0 allocations)
    case 4:   // Set/query color palette (absorbed)
    case 10:  // Set/query foreground color (absorbed)
    case 11:  // Set/query background color (absorbed)
    case 12:  // Set/query cursor color (absorbed)
    case 112: // Reset cursor color (absorbed)
    default:
        break;
    }

    m_oscBuffer.clear();
}

void VtParser::handleCsiCommand(char command) {
    int p1 = csiParam(0, 0);
    int p2 = csiParam(1, 0);

    // DECSCUSR (Set cursor style): CSI Ps SP q
    if (m_csiIntermediate == ' ' && command == 'q') {
        int style = csiParam(0, 1);
        QString shape = "Block";
        bool blink = true;
        switch (style) {
        case 0:
        case 1: shape = "Block"; blink = true; break;
        case 2: shape = "Block"; blink = false; break;
        case 3: shape = "Underline"; blink = true; break;
        case 4: shape = "Underline"; blink = false; break;
        case 5: shape = "Bar"; blink = true; break;
        case 6: shape = "Bar"; blink = false; break;
        default: break;
        }
        emit cursorStyleChanged(shape, blink);
        return;
    }

    if (m_csiPrefix == '?') {
        // DEC Private Modes
        int count = std::max(1, m_csiParamCount);
        for (int i = 0; i < count; ++i) {
            int mode = csiParam(i, 0);
            if (command == 'h') { // Set mode
                if (mode == 1) { // DECCKM: Application Cursor Keys Mode
                    m_cursorKeysApplicationMode = true;
                } else if (mode == 7) { // DECAWM: Auto-wrap mode
                    m_autoWrap = true;
                } else if (mode == 9) { // SET_X10_MOUSE
                    m_mouseTracking = MouseTrackingMode::X10;
                    emit mouseTrackingChanged(m_mouseTracking);
                } else if (mode == 12) { // att610: Start blinking cursor
                    emit cursorStyleChanged("", true);
                } else if (mode == 25) { // DECTCEM: Show cursor
                    m_cursorVisible = true;
                } else if (mode == 1000) { // SET_VT200_MOUSE (Normal tracking)
                    m_mouseTracking = MouseTrackingMode::Normal;
                    emit mouseTrackingChanged(m_mouseTracking);
                } else if (mode == 1002) { // SET_BTN_EVENT_MOUSE (Button-event / drag tracking)
                    m_mouseTracking = MouseTrackingMode::ButtonEvent;
                    emit mouseTrackingChanged(m_mouseTracking);
                } else if (mode == 1003) { // SET_ANY_EVENT_MOUSE (Any-event tracking)
                    m_mouseTracking = MouseTrackingMode::AnyEvent;
                    emit mouseTrackingChanged(m_mouseTracking);
                } else if (mode == 1004) { // SET_FOCUS_EVENT_MOUSE
                    m_focusReporting = true;
                } else if (mode == 1005) { // SET_UTF8_EXT_MODE_MOUSE
                    m_mouseFormat = MouseFormat::Utf8;
                } else if (mode == 1006) { // SET_SGR_EXT_MODE_MOUSE
                    m_mouseFormat = MouseFormat::Sgr;
                } else if (mode == 1007) { // SET_ALTERNATE_SCROLL
                    m_alternateScroll = true;
                } else if (mode == 1015) { // SET_URXVT_EXT_MODE_MOUSE
                    m_mouseFormat = MouseFormat::Urxvt;
                } else if (mode == 2004) { // Bracketed Paste Mode
                    m_bracketedPasteMode = true;
                } else if (mode == 2026) { // Synchronized output mode
                    m_syncUpdateMode = true;
                } else if (mode == 1049) { // Alternate Screen Buffer with cursor save
                    m_savedCursorRow = m_cursorRow;
                    m_savedCursorCol = m_cursorCol;
                    m_useAltScreen = true;
                    for (int r = 0; r < m_rows; ++r) {
                        if (m_altScreen[r].size() == m_cols) {
                            for (int c = 0; c < m_cols; ++c) m_altScreen[r][c] = m_defaultCell;
                        } else {
                            m_altScreen[r] = createEmptyLine();
                        }
                    }
                } else if (mode == 47 || mode == 1047) {
                    m_useAltScreen = true;
                }
            } else if (command == 'l') { // Reset mode
                if (mode == 1) { // DECCKM: Normal Cursor Keys Mode
                    m_cursorKeysApplicationMode = false;
                } else if (mode == 7) { // DECAWM: Disable auto-wrap mode
                    m_autoWrap = false;
                } else if (mode == 9 || mode == 1000 || mode == 1002 || mode == 1003) {
                    m_mouseTracking = MouseTrackingMode::None;
                    emit mouseTrackingChanged(m_mouseTracking);
                } else if (mode == 12) { // att610: Stop blinking cursor
                    emit cursorStyleChanged("", false);
                } else if (mode == 25) { // DECTCEM: Hide cursor
                    m_cursorVisible = false;
                } else if (mode == 1004) { // Disable focus reporting
                    m_focusReporting = false;
                } else if (mode == 1005 || mode == 1006 || mode == 1015) {
                    m_mouseFormat = MouseFormat::LegacyX10;
                } else if (mode == 1007) { // Disable alternate scroll
                    m_alternateScroll = false;
                } else if (mode == 2004) { // Bracketed Paste Mode
                    m_bracketedPasteMode = false;
                } else if (mode == 2026) { // Synchronized output mode
                    m_syncUpdateMode = false;
                } else if (mode == 1049) { // Restore primary buffer and cursor
                    m_useAltScreen = false;
                    m_cursorRow = m_savedCursorRow;
                    m_cursorCol = m_savedCursorCol;
                    clampCursor();
                } else if (mode == 47 || mode == 1047) {
                    m_useAltScreen = false;
                }
            }
        }
        if (command == 'u') {
            // Kitty keyboard protocol query: CSI ? u
            emit responseRequired("\x1B[?0u");
        }
        return;
    }

    if (m_csiPrefix == '>' || m_csiPrefix == '=' || m_csiPrefix == '<') {
        if (m_csiPrefix == '>' && command == 'c') {
            emit responseRequired("\x1B[>0;10;1c"); // Secondary DA: NiceTerm terminal version
        }
        // Absorb vendor extensions: Kitty keyboard protocol (=u, >u, <u) and xterm modifyOtherKeys (>m)
        return;
    }

    switch (command) {
    case 'A': // CUU - Cursor Up
        m_cursorRow = std::max(0, m_cursorRow - (p1 == 0 ? 1 : p1));
        break;
    case 'B': // CUD - Cursor Down
        m_cursorRow = std::min(m_rows - 1, m_cursorRow + (p1 == 0 ? 1 : p1));
        break;
    case 'C': // CUF - Cursor Forward
        m_cursorCol = std::min(m_cols - 1, m_cursorCol + (p1 == 0 ? 1 : p1));
        break;
    case 'D': // CUB - Cursor Back
        m_cursorCol = std::max(0, m_cursorCol - (p1 == 0 ? 1 : p1));
        break;
    case 'E': { // CNL - Cursor Next Line
        int count = (p1 <= 0 ? 1 : p1);
        m_cursorRow = std::min(m_rows - 1, m_cursorRow + count);
        m_cursorCol = 0;
        break;
    }
    case 'F': { // CPL - Cursor Previous Line
        int count = (p1 <= 0 ? 1 : p1);
        m_cursorRow = std::max(0, m_cursorRow - count);
        m_cursorCol = 0;
        break;
    }
    case 'G':
    case '`': { // CHA - Cursor Character Absolute (1-based column)
        int c = (p1 <= 0 ? 1 : p1) - 1;
        m_cursorCol = std::clamp(c, 0, m_cols - 1);
        break;
    }
    case 'd': { // VPA - Line Position Absolute (1-based row)
        int r = (p1 <= 0 ? 1 : p1) - 1;
        m_cursorRow = std::clamp(r, 0, m_rows - 1);
        break;
    }
    case 'H': // CUP - Cursor Position (1-based)
    case 'f': {
        int r = (p1 <= 0 ? 1 : p1) - 1;
        int c = (p2 <= 0 ? 1 : p2) - 1;
        m_cursorRow = std::clamp(r, 0, m_rows - 1);
        m_cursorCol = std::clamp(c, 0, m_cols - 1);
        break;
    }
    case 'I': { // CHT - Cursor Forward Tabulation
        int count = (p1 <= 0 ? 1 : p1);
        for (int i = 0; i < count; ++i) tab();
        break;
    }
    case 'J': { // ED - Erase in Display
        QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
        if (p1 == 0) { // Cursor to end
            for (int c = m_cursorCol; c < m_cols; ++c) active[m_cursorRow][c] = m_defaultCell;
            for (int r = m_cursorRow + 1; r < m_rows; ++r) {
                for (int c = 0; c < m_cols; ++c) active[r][c] = m_defaultCell;
            }
        } else if (p1 == 1) { // Start to cursor
            for (int r = 0; r < m_cursorRow; ++r) {
                for (int c = 0; c < m_cols; ++c) active[r][c] = m_defaultCell;
            }
            for (int c = 0; c <= m_cursorCol && c < m_cols; ++c) active[m_cursorRow][c] = m_defaultCell;
        } else if (p1 == 2) { // Clear screen
            for (int r = 0; r < m_rows; ++r) {
                for (int c = 0; c < m_cols; ++c) active[r][c] = m_defaultCell;
            }
        } else if (p1 == 3) { // Clear scrollback
            m_scrollback.clear();
        }
        break;
    }
    case 'K': { // EL - Erase in Line
        QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
        if (p1 == 0) { // Cursor to end
            for (int c = m_cursorCol; c < m_cols; ++c) active[m_cursorRow][c] = m_defaultCell;
        } else if (p1 == 1) { // Start to cursor
            for (int c = 0; c <= m_cursorCol && c < m_cols; ++c) active[m_cursorRow][c] = m_defaultCell;
        } else if (p1 == 2) { // All of line
            for (int c = 0; c < m_cols; ++c) active[m_cursorRow][c] = m_defaultCell;
        }
        break;
    }
    case 'L': // IL - Insert Line
        insertLines(p1 <= 0 ? 1 : p1);
        break;
    case 'M': // DL - Delete Line
        deleteLines(p1 <= 0 ? 1 : p1);
        break;
    case 'P': // DCH - Delete Character
        deleteCharacters(p1 <= 0 ? 1 : p1);
        break;
    case 'S': // SU - Scroll Up
        scrollUp(p1 <= 0 ? 1 : p1);
        break;
    case 'T': // SD - Scroll Down
        scrollDown(p1 <= 0 ? 1 : p1);
        break;
    case 'X': // ECH - Erase Character
        eraseCharacters(p1 <= 0 ? 1 : p1);
        break;
    case 'Z': { // CBT - Cursor Backward Tabulation
        int count = (p1 <= 0 ? 1 : p1);
        for (int i = 0; i < count; ++i) backTab();
        break;
    }
    case '@': // ICH - Insert Character
        insertCharacters(p1 <= 0 ? 1 : p1);
        break;
    case 'b': { // REP - Repeat Preceding Character (ECMA-48)
        int count = (p1 <= 0 ? 1 : p1);
        repeatCharacter(count);
        break;
    }
    case 'c': // DA - Device Attributes
        if (m_csiPrefix == '>') {
            emit responseRequired("\x1B[>0;10;1c"); // Secondary DA: NiceTerm terminal version
        } else {
            emit responseRequired("\x1B[?1;2c"); // Primary DA: VT100 with AVO
        }
        break;
    case 'g': // TBC - Tab Clear (absorbed)
        break;
    case 'm': // SGR - Select Graphic Rendition
        handleSgr();
        break;
    case 'n': // DSR - Device Status Report
        if (p1 == 6) { // CPR - Cursor Position Report
            emit responseRequired(QString("\x1B[%1;%2R").arg(m_cursorRow + 1).arg(m_cursorCol + 1).toUtf8());
        } else if (p1 == 5) {
            emit responseRequired("\x1B[0n");
        }
        break;
    case 'q': // DECLL - Load LEDs (absorbed)
        break;
    case 'r': // DECSTBM - Set Top and Bottom Margins
        m_topMargin = (p1 > 0 ? p1 - 1 : 0);
        m_bottomMargin = (p2 > 0 ? p2 - 1 : m_rows - 1);
        m_cursorRow = m_topMargin;
        m_cursorCol = 0;
        break;
    case 's': // Save cursor (ANSI.SYS)
        if (m_csiPrefix == '\0') {
            m_savedCursorRow = m_cursorRow;
            m_savedCursorCol = m_cursorCol;
        }
        break;
    case 't': { // Window manipulation (safely absorbed; size report if requested)
        if (p1 == 18) { // Report terminal size in characters
            emit responseRequired(QString("\x1B[8;%1;%2t").arg(m_rows).arg(m_cols).toUtf8());
        }
        break;
    }
    case 'u': // Restore cursor (ANSI.SYS)
        if (m_csiPrefix == '\0') {
            m_cursorRow = m_savedCursorRow;
            m_cursorCol = m_savedCursorCol;
            clampCursor();
        }
        break;
    default:
        break;
    }
}

void VtParser::handleSgr() {
    if (m_csiParamCount == 0) {
        m_currentCell = m_defaultCell;
        return;
    }

    for (int i = 0; i < m_csiParamCount; ++i) {
        int code = m_csiParams[i];
        if (code == 0) {
            m_currentCell = m_defaultCell;
        } else if (code == 1) {
            m_currentCell.setAttribute(Attr_Bold, true);
        } else if (code == 2) {
            m_currentCell.setAttribute(Attr_Dim, true);
        } else if (code == 3) {
            m_currentCell.setAttribute(Attr_Italic, true);
        } else if (code == 4) {
            m_currentCell.setAttribute(Attr_Underline, true);
        } else if (code == 5) {
            m_currentCell.setAttribute(Attr_Blink, true);
        } else if (code == 7) {
            m_currentCell.setAttribute(Attr_Reverse, true);
        } else if (code == 22) {
            m_currentCell.setAttribute(Attr_Bold, false);
            m_currentCell.setAttribute(Attr_Dim, false);
        } else if (code == 23) {
            m_currentCell.setAttribute(Attr_Italic, false);
        } else if (code == 24) {
            m_currentCell.setAttribute(Attr_Underline, false);
        } else if (code == 25) {
            m_currentCell.setAttribute(Attr_Blink, false);
        } else if (code == 27) {
            m_currentCell.setAttribute(Attr_Reverse, false);
        } else if (code >= 30 && code <= 37) {
            m_currentCell.fgColor = AnsiPalette::getColor(code - 30, m_colorScheme);
        } else if (code == 39) {
            m_currentCell.fgColor = m_defaultCell.fgColor;
        } else if (code >= 40 && code <= 47) {
            m_currentCell.bgColor = AnsiPalette::getColor(code - 40, m_colorScheme);
        } else if (code == 49) {
            m_currentCell.bgColor = m_defaultCell.bgColor;
        } else if (code >= 90 && code <= 97) {
            m_currentCell.fgColor = AnsiPalette::getColor(code - 90 + 8, m_colorScheme);
        } else if (code >= 100 && code <= 107) {
            m_currentCell.bgColor = AnsiPalette::getColor(code - 100 + 8, m_colorScheme);
        } else if (code == 38 || code == 48) { // 256 or TrueColor
            bool isFg = (code == 38);
            if (i + 1 < m_csiParamCount) {
                int mode = m_csiParams[i + 1];
                if (mode == 5 && i + 2 < m_csiParamCount) { // 256 colors
                    int idx = m_csiParams[i + 2];
                    QRgb c = AnsiPalette::getColor(idx, m_colorScheme);
                    if (isFg) m_currentCell.fgColor = c; else m_currentCell.bgColor = c;
                    i += 2;
                } else if (mode == 2 && i + 4 < m_csiParamCount) { // RGB TrueColor
                    int r = m_csiParams[i + 2];
                    int g = m_csiParams[i + 3];
                    int b = m_csiParams[i + 4];
                    QRgb c = qRgb(r, g, b);
                    if (isFg) m_currentCell.fgColor = c; else m_currentCell.bgColor = c;
                    i += 4;
                }
            }
        }
    }
}

void VtParser::scrollUp(int count) {
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    for (int k = 0; k < count; ++k) {
        if (!m_useAltScreen && m_topMargin == 0) {
            m_scrollback.push_back(active[0]);
            if (static_cast<int>(m_scrollback.size()) > m_maxScrollback) {
                m_scrollback.pop_front();
            }
        }
        for (int r = m_topMargin; r < m_bottomMargin; ++r) {
            active[r] = std::move(active[r + 1]);
        }
        if (active[m_bottomMargin].size() == m_cols) {
            for (int c = 0; c < m_cols; ++c) {
                active[m_bottomMargin][c] = m_defaultCell;
            }
        } else {
            active[m_bottomMargin] = createEmptyLine();
        }
    }
}

void VtParser::newLine() {
    if (m_cursorRow >= m_bottomMargin) {
        scrollUp(1);
    } else {
        m_cursorRow++;
    }
}

void VtParser::carriageReturn() {
    m_cursorCol = 0;
}

void VtParser::backspace() {
    if (m_cursorCol > 0) {
        m_cursorCol--;
    }
}

void VtParser::tab() {
    m_cursorCol = (m_cursorCol / 8 + 1) * 8;
    if (m_cursorCol >= m_cols) {
        m_cursorCol = m_cols - 1;
    }
}

void VtParser::reverseIndex() {
    if (m_cursorRow <= m_topMargin) {
        scrollDown(1);
    } else {
        m_cursorRow--;
    }
}

void VtParser::scrollDown(int count) {
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    for (int k = 0; k < count; ++k) {
        for (int r = m_bottomMargin; r > m_topMargin; --r) {
            active[r] = std::move(active[r - 1]);
        }
        if (active[m_topMargin].size() == m_cols) {
            for (int c = 0; c < m_cols; ++c) {
                active[m_topMargin][c] = m_defaultCell;
            }
        } else {
            active[m_topMargin] = createEmptyLine();
        }
    }
}

void VtParser::insertChar(char32_t c) {
    if (m_decLineDrawing && c >= 0x5F && c <= 0x7E) {
        switch (c) {
        case 'q': c = 0x2500; break; // ─
        case 'x': c = 0x2502; break; // │
        case 'l': c = 0x250C; break; // ┌
        case 'k': c = 0x2510; break; // ┐
        case 'm': c = 0x2514; break; // └
        case 'j': c = 0x2518; break; // ┘
        case 't': c = 0x251C; break; // ├
        case 'u': c = 0x2524; break; // ┤
        case 'v': c = 0x2534; break; // ┴
        case 'w': c = 0x252C; break; // ┬
        case 'n': c = 0x253C; break; // ┼
        case 'a': c = 0x2592; break; // ▒
        case '`': c = 0x2666; break; // ♦
        case '~': c = 0x00B7; break; // ·
        default: break;
        }
    }

    int w = 1;
    if (c > 127) {
        w = TerminalCell::unicodeWidth(c);
        if (w <= 0) {
            return; // Zero-width or combining character
        }
    }
    m_lastPrintedChar = c;

    if (w == 2) {
        // Double-width character (CJK / Emoji)
        // If at the last column, wrap to next line first to prevent splitting
        if (m_cursorCol >= m_cols - 1) {
            if (m_autoWrap) {
                m_cursorCol = 0;
                newLine();
            } else {
                m_cursorCol = std::max(0, m_cols - 2);
            }
        }

        QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
        TerminalCell cell = m_currentCell;
        cell.codepoint = c;
        cell.width = 2;
        active[m_cursorRow][m_cursorCol] = cell;

        // Continuation placeholder cell
        if (m_cursorCol + 1 < m_cols) {
            TerminalCell cont = m_currentCell;
            cont.codepoint = ' ';
            cont.width = 0;
            cont.setAttribute(Attr_WideContinuation);
            active[m_cursorRow][m_cursorCol + 1] = cont;
        }
        if (m_autoWrap || m_cursorCol < m_cols - 2) {
            m_cursorCol += 2;
        }
        return;
    }

    // Normal width 1 character
    if (m_cursorCol >= m_cols) {
        if (m_autoWrap) {
            m_cursorCol = 0;
            newLine();
        } else {
            m_cursorCol = m_cols - 1;
        }
    }

    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    TerminalCell cell = m_currentCell;
    cell.codepoint = c;
    cell.width = 1;
    active[m_cursorRow][m_cursorCol] = cell;
    if (m_autoWrap || m_cursorCol < m_cols - 1) {
        m_cursorCol++;
    }
}

void VtParser::insertLines(int count) {
    if (m_cursorRow < m_topMargin || m_cursorRow > m_bottomMargin) return;
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;

    int bottom = m_bottomMargin;
    for (int r = bottom; r >= m_cursorRow + count; --r) {
        active[r] = std::move(active[r - count]);
    }
    for (int r = m_cursorRow; r < std::min(bottom + 1, m_cursorRow + count); ++r) {
        if (active[r].size() == m_cols) {
            for (int c = 0; c < m_cols; ++c) active[r][c] = m_defaultCell;
        } else {
            active[r] = createEmptyLine();
        }
    }
}

void VtParser::deleteLines(int count) {
    if (m_cursorRow < m_topMargin || m_cursorRow > m_bottomMargin) return;
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;

    int bottom = m_bottomMargin;
    for (int r = m_cursorRow; r <= bottom - count; ++r) {
        active[r] = std::move(active[r + count]);
    }
    for (int r = std::max(m_cursorRow, bottom - count + 1); r <= bottom; ++r) {
        if (active[r].size() == m_cols) {
            for (int c = 0; c < m_cols; ++c) active[r][c] = m_defaultCell;
        } else {
            active[r] = createEmptyLine();
        }
    }
}

void VtParser::insertCharacters(int count) {
    if (m_cursorRow < 0 || m_cursorRow >= m_rows) return;
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    TerminalLine& line = active[m_cursorRow];

    for (int c = m_cols - 1; c >= m_cursorCol + count; --c) {
        line[c] = line[c - count];
    }
    for (int c = m_cursorCol; c < std::min(m_cols, m_cursorCol + count); ++c) {
        line[c] = m_defaultCell;
    }
}

void VtParser::deleteCharacters(int count) {
    if (m_cursorRow < 0 || m_cursorRow >= m_rows) return;
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    TerminalLine& line = active[m_cursorRow];

    for (int c = m_cursorCol; c <= m_cols - 1 - count; ++c) {
        line[c] = line[c + count];
    }
    for (int c = std::max(m_cursorCol, m_cols - count); c < m_cols; ++c) {
        line[c] = m_defaultCell;
    }
}

void VtParser::eraseCharacters(int count) {
    if (m_cursorRow < 0 || m_cursorRow >= m_rows) return;
    QVector<TerminalLine>& active = m_useAltScreen ? m_altScreen : m_screen;
    TerminalLine& line = active[m_cursorRow];

    for (int c = m_cursorCol; c < std::min(m_cols, m_cursorCol + count); ++c) {
        line[c] = m_defaultCell;
    }
}

void VtParser::repeatCharacter(int count) {
    for (int i = 0; i < count; ++i) {
        insertChar(m_lastPrintedChar);
    }
}

void VtParser::backTab() {
    if (m_cursorCol <= 0) return;
    m_cursorCol = ((m_cursorCol - 1) / 8) * 8;
}

} // namespace NiceTerm

