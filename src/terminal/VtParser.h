#ifndef NICETERM_VTPARSER_H
#define NICETERM_VTPARSER_H

#include "TerminalCell.h"
#include <QObject>
#include <QVector>
#include <QString>
#include <QByteArray>
#include <deque>

namespace NiceTerm {

enum class MouseTrackingMode {
    None,
    X10,         // Mode 9: Button press only
    Normal,      // Mode 1000: Button press & release
    ButtonEvent, // Mode 1002: Button press, release, motion while button pressed
    AnyEvent     // Mode 1003: Button press, release, all motion
};

enum class MouseFormat {
    LegacyX10,   // Default: \x1b[M<Cb+32><Cx+32><Cy+32>
    Utf8,        // Mode 1005: UTF-8 encoded coordinates
    Sgr,         // Mode 1006: \x1b[<Cb;Cx;CyM / m
    Urxvt        // Mode 1015: \x1b[<Cb+32>;Cx;CyM
};

class VtParser : public QObject {
    Q_OBJECT
public:
    explicit VtParser(int rows = 24, int cols = 80, QObject* parent = nullptr);

    void resize(int rows, int cols);
    void feed(const QByteArray& data);
    void clear();
    void clearScrollback();

    int rows() const { return m_rows; }
    int cols() const { return m_cols; }
    int cursorRow() const { return m_cursorRow; }
    int cursorCol() const { return m_cursorCol; }
    bool isCursorVisible() const { return m_cursorVisible; }
    bool isCursorKeysApplicationMode() const { return m_cursorKeysApplicationMode; }
    bool isBracketedPasteMode() const { return m_bracketedPasteMode; }
    bool isAutoWrap() const { return m_autoWrap; }
    QString currentDirectory() const { return m_currentDirectory; }

    MouseTrackingMode mouseTracking() const { return m_mouseTracking; }
    MouseFormat mouseFormat() const { return m_mouseFormat; }
    bool isFocusReporting() const { return m_focusReporting; }
    bool isAlternateScroll() const { return m_alternateScroll; }
    bool isUsingAltScreen() const { return m_useAltScreen; }

    int scrollbackCount() const { return static_cast<int>(m_scrollback.size()); }
    const TerminalLine& getScreenLine(int row) const;
    const TerminalLine& getScrollbackLine(int index) const;

    void setColorScheme(const QString& schemeName);
    const QString& colorScheme() const { return m_colorScheme; }
    QRgb defaultFgColor() const { return m_defaultCell.fgColor; }
    QRgb defaultBgColor() const { return m_defaultCell.bgColor; }
    void setMaxScrollback(int maxLines) { m_maxScrollback = maxLines; }

signals:
    void screenUpdated();
    void bellTriggered();
    void titleChanged(const QString& title);
    void responseRequired(const QByteArray& response);
    void cursorStyleChanged(const QString& shape, bool blink);
    void currentDirectoryChanged(const QString& path);
    void clipboardWriteRequested(const QString& text);
    void mouseTrackingChanged(NiceTerm::MouseTrackingMode mode);

private:
    enum ParserState {
        State_Normal,
        State_Escape,
        State_Escape_2,
        State_Csi,
        State_Osc,
        State_Dcs
    };

    void processByte(quint8 byte);
    void processUtf8Byte(quint8 byte);
    void handleCsiCommand(char command);
    void handleSgr();
    void handleOsc();
    void scrollUp(int count = 1);
    void scrollDown(int count = 1);
    void reverseIndex();
    void newLine();
    void carriageReturn();
    void backspace();
    void tab();
    void backTab();
    void insertChar(char32_t c);
    void insertLines(int count);
    void deleteLines(int count);
    void insertCharacters(int count);
    void deleteCharacters(int count);
    void eraseCharacters(int count);
    void repeatCharacter(int count);

    TerminalLine createEmptyLine() const;
    void clampCursor();

    int m_rows = 24;
    int m_cols = 80;
    int m_cursorRow = 0;
    int m_cursorCol = 0;
    int m_savedCursorRow = 0;
    int m_savedCursorCol = 0;
    bool m_cursorVisible = true;
    bool m_cursorKeysApplicationMode = false;
    char m_escapePrefix = '\0';
    bool m_decLineDrawing = false;
    bool m_bracketedPasteMode = false;
    bool m_syncUpdateMode = false;
    bool m_autoWrap = true;
    char32_t m_lastPrintedChar = ' ';
    QString m_currentDirectory;

    int m_topMargin = 0;
    int m_bottomMargin = 23;

    int m_maxScrollback = 10000;
    QString m_colorScheme = "NiceTerm Dark";

    TerminalCell m_currentCell;
    TerminalCell m_defaultCell;

    QVector<TerminalLine> m_screen;
    QVector<TerminalLine> m_altScreen;
    bool m_useAltScreen = false;
    std::deque<TerminalLine> m_scrollback;

    // Mouse Tracking Modes & Protocols
    MouseTrackingMode m_mouseTracking = MouseTrackingMode::None;
    MouseFormat m_mouseFormat = MouseFormat::LegacyX10;
    bool m_focusReporting = false;
    bool m_alternateScroll = true;

    // Streaming UTF-8 state decoder
    char32_t m_utf8Codepoint = 0;
    int m_utf8BytesRemaining = 0;

    // Parser State Machine
    ParserState m_state = State_Normal;
    static constexpr int MAX_CSI_PARAMS = 16;
    int m_csiParams[MAX_CSI_PARAMS] = {0};
    int m_csiParamCount = 0;
    char m_csiPrefix = '\0';
    char m_csiIntermediate = '\0';
    int m_currentParam = 0;
    bool m_hasParam = false;
    QByteArray m_oscBuffer;
    int m_dcsBytesCount = 0;

    inline int csiParam(int index, int defaultValue = 0) const {
        return (index >= 0 && index < m_csiParamCount) ? m_csiParams[index] : defaultValue;
    }
};

} // namespace NiceTerm

#endif // NICETERM_VTPARSER_H

