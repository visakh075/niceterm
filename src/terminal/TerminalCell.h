#ifndef NICETERM_TERMINALCELL_H
#define NICETERM_TERMINALCELL_H

#include <QColor>
#include <QVector>

namespace NiceTerm {

enum CellAttribute : quint8 {
    Attr_None             = 0,
    Attr_Bold             = 1 << 0,
    Attr_Dim              = 1 << 1,
    Attr_Italic           = 1 << 2,
    Attr_Underline        = 1 << 3,
    Attr_Blink            = 1 << 4,
    Attr_Reverse          = 1 << 5,
    Attr_WideContinuation = 1 << 6  // Second cell of a 2-column wide character
};

struct TerminalCell {
    char32_t codepoint = ' ';
    QRgb fgColor = 0xFFCCCCCC; // Default light gray
    QRgb bgColor = 0xFF1E1E1E; // Default dark background
    quint8 attributes = Attr_None;
    quint8 width = 1;          // 1 = normal, 2 = wide (CJK / emoji), 0 = continuation / zero-width

    bool operator==(const TerminalCell& other) const {
        return codepoint == other.codepoint &&
               fgColor == other.fgColor &&
               bgColor == other.bgColor &&
               attributes == other.attributes &&
               width == other.width;
    }

    bool hasAttribute(CellAttribute attr) const {
        return (attributes & attr) != 0;
    }

    void setAttribute(CellAttribute attr, bool enable = true) {
        if (enable) {
            attributes |= attr;
        } else {
            attributes &= ~attr;
        }
    }

    static int unicodeWidth(char32_t cp);
};

using TerminalLine = QVector<TerminalCell>;

// Helper for standard 256 ANSI palette
class AnsiPalette {
public:
    static QRgb getColor(int index, const QString& schemeName = "NiceTerm Dark");
    static QRgb getDefaultFg(const QString& schemeName = "NiceTerm Dark");
    static QRgb getDefaultBg(const QString& schemeName = "NiceTerm Dark");
};

} // namespace NiceTerm

#endif // NICETERM_TERMINALCELL_H

