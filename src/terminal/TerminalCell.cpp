#include "TerminalCell.h"
#include "ui/Theme.h"

namespace NiceTerm {

static const QRgb s_ansiStandard[16] = {
    qRgb(0, 0, 0),        // 0: Black
    qRgb(205, 49, 49),    // 1: Red
    qRgb(13, 188, 121),   // 2: Green
    qRgb(229, 229, 16),   // 3: Yellow
    qRgb(36, 114, 200),   // 4: Blue
    qRgb(188, 63, 188),   // 5: Magenta
    qRgb(17, 168, 205),   // 6: Cyan
    qRgb(229, 229, 229),  // 7: White
    qRgb(102, 102, 102),  // 8: Bright Black (Gray)
    qRgb(241, 76, 76),    // 9: Bright Red
    qRgb(35, 209, 139),   // 10: Bright Green
    qRgb(245, 245, 67),   // 11: Bright Yellow
    qRgb(59, 142, 234),   // 12: Bright Blue
    qRgb(214, 112, 214),  // 13: Bright Magenta
    qRgb(41, 184, 219),   // 14: Bright Cyan
    qRgb(255, 255, 255)   // 15: Bright White
};

QRgb AnsiPalette::getDefaultFg(const QString& schemeName) {
    if (schemeName == "TeraTerm Green") {
        return qRgb(0, 255, 65); // Classic phosphorus green
    } else if (schemeName == "Solarized Dark") {
        return qRgb(131, 148, 150);
    } else if (schemeName == "Classic Light") {
        return qRgb(30, 30, 30);
    }
    // Default to active Theme's configured terminal foreground
    return Theme::terminalFgColor().rgb();
}

QRgb AnsiPalette::getDefaultBg(const QString& schemeName) {
    if (schemeName == "TeraTerm Green") {
        return qRgb(0, 0, 0); // Pitch black
    } else if (schemeName == "Solarized Dark") {
        return qRgb(0, 43, 54);
    } else if (schemeName == "Classic Light") {
        return qRgb(250, 250, 250);
    }
    // Default to active Theme's configured terminal background
    return Theme::terminalBgColor().rgb();
}

QRgb AnsiPalette::getColor(int index, const QString& schemeName) {
    if (index < 0) return getDefaultFg(schemeName);

    if (index < 16) {
        if (schemeName == "TeraTerm Green") {
            if (index == 2 || index == 10) return qRgb(0, 255, 65);
            if (index == 0) return qRgb(0, 0, 0);
            return s_ansiStandard[index];
        } else if (schemeName == "Solarized Dark" || schemeName == "Classic Light") {
            return s_ansiStandard[index];
        }
        // NiceTerm Dark / Theme returns the theme's configured ANSI color
        return Theme::ansiColor(index);
    }

    if (index >= 16 && index <= 231) {
        // 6x6x6 color cube
        int code = index - 16;
        int r = (code / 36) % 6;
        int g = (code / 6) % 6;
        int b = code % 6;
        return qRgb(r ? (r * 40 + 55) : 0,
                    g ? (g * 40 + 55) : 0,
                    b ? (b * 40 + 55) : 0);
    }

    if (index >= 232 && index <= 255) {
        // 24 grayscale shades
        int gray = (index - 232) * 10 + 8;
        return qRgb(gray, gray, gray);
    }

    return getDefaultFg(schemeName);
}

int TerminalCell::unicodeWidth(char32_t cp) {
    // Control characters and non-printables
    if (cp < 32 || (cp >= 0x7F && cp < 0xA0)) {
        return 0;
    }

    // Combining diacritical marks & zero-width controls
    if ((cp >= 0x0300 && cp <= 0x036F) || // Combining Diacritical Marks
        (cp >= 0x1AB0 && cp <= 0x1AFF) || // Combining Diacritical Marks Extended
        (cp >= 0x1DC0 && cp <= 0x1DFF) || // Combining Diacritical Marks Supplement
        (cp >= 0x200B && cp <= 0x200F) || // Zero-width spaces & marks
        (cp >= 0x202A && cp <= 0x202E) || // BiDi controls
        (cp >= 0x2060 && cp <= 0x206F) || // Invisible operators
        (cp >= 0xFE00 && cp <= 0xFE0F) || // Variation Selectors
        (cp >= 0xFE20 && cp <= 0xFE2F) || // Combining Half Marks
        (cp >= 0xE0100 && cp <= 0xE01EF)) { // Variation Selectors Supplement
        return 0;
    }

    // East Asian Wide & Fullwidth character ranges (Unicode Standard Annex #11)
    if ((cp >= 0x1100 && cp <= 0x115F) ||  // Hangul Jamo
        (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) || // CJK Radicals, Ideographs, Yi
        (cp >= 0xAC00 && cp <= 0xD7A3) ||  // Hangul Syllables
        (cp >= 0xF900 && cp <= 0xFAFF) ||  // CJK Compatibility Ideographs
        (cp >= 0xFE10 && cp <= 0xFE19) ||  // Vertical Forms
        (cp >= 0xFE30 && cp <= 0xFE6F) ||  // CJK Compatibility Forms
        (cp >= 0xFF01 && cp <= 0xFF60) ||  // Fullwidth Forms
        (cp >= 0xFFE0 && cp <= 0xFFE6) ||  // Fullwidth Signs
        (cp >= 0x1F300 && cp <= 0x1F64F) || // Miscellaneous Symbols and Pictographs, Emoticons
        (cp >= 0x1F680 && cp <= 0x1F6FF) || // Transport and Map Symbols
        (cp >= 0x1F900 && cp <= 0x1F9FF) || // Supplemental Symbols and Pictographs
        (cp >= 0x1FA70 && cp <= 0x1FAFF) || // Symbols and Pictographs Extended-A
        (cp >= 0x20000 && cp <= 0x2FFFD) || // CJK Unified Ideographs Extension B, C, D, E, F
        (cp >= 0x30000 && cp <= 0x3FFFD)) { // CJK Unified Ideographs Extension G, etc.
        return 2;
    }

    return 1;
}

} // namespace NiceTerm

