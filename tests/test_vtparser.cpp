#include <QCoreApplication>
#include <QTest>
#include "../src/terminal/VtParser.h"

using namespace NiceTerm;

class TestVtParser : public QObject {
    Q_OBJECT
private slots:
    void testBasicTextAndNewline() {
        VtParser parser(24, 80);
        parser.feed("Hello\r\nWorld");

        const TerminalLine& line0 = parser.getScreenLine(0);
        const TerminalLine& line1 = parser.getScreenLine(1);

        QCOMPARE(line0[0].codepoint, static_cast<char32_t>('H'));
        QCOMPARE(line0[1].codepoint, static_cast<char32_t>('e'));
        QCOMPARE(line0[2].codepoint, static_cast<char32_t>('l'));
        QCOMPARE(line0[3].codepoint, static_cast<char32_t>('l'));
        QCOMPARE(line0[4].codepoint, static_cast<char32_t>('o'));

        QCOMPARE(line1[0].codepoint, static_cast<char32_t>('W'));
        QCOMPARE(line1[1].codepoint, static_cast<char32_t>('o'));
        QCOMPARE(line1[2].codepoint, static_cast<char32_t>('r'));
        QCOMPARE(line1[3].codepoint, static_cast<char32_t>('l'));
        QCOMPARE(line1[4].codepoint, static_cast<char32_t>('d'));
    }

    void testCursorMovement() {
        VtParser parser(24, 80);
        // Move to row 5, col 10 (1-based index)
        parser.feed("\033[5;10H");
        QCOMPARE(parser.cursorRow(), 4);
        QCOMPARE(parser.cursorCol(), 9);

        // Move Up 2
        parser.feed("\033[2A");
        QCOMPARE(parser.cursorRow(), 2);

        // Move Right 3
        parser.feed("\033[3C");
        QCOMPARE(parser.cursorCol(), 12);
    }

    void testAnsiColorsAndAttributes() {
        VtParser parser(24, 80);
        // Set Bold (1) and Red foreground (31)
        parser.feed("\033[1;31mR\033[0m");

        const TerminalLine& line0 = parser.getScreenLine(0);
        QCOMPARE(line0[0].codepoint, static_cast<char32_t>('R'));
        QVERIFY(line0[0].hasAttribute(Attr_Bold));
        QCOMPARE(line0[0].fgColor, AnsiPalette::getColor(1, "NiceTerm Dark"));
    }

    void testScrollback() {
        VtParser parser(5, 40); // 5 rows
        for (int i = 0; i < 10; ++i) {
            parser.feed(QString("Line %1\r\n").arg(i).toUtf8());
        }

        // Lines pushed off the top must be in scrollback
        QVERIFY(parser.scrollbackCount() > 0);
        const TerminalLine& firstScrolled = parser.getScrollbackLine(0);
        QCOMPARE(firstScrolled[0].codepoint, static_cast<char32_t>('L'));
        QCOMPARE(firstScrolled[5].codepoint, static_cast<char32_t>('0'));
    }

    void testSgr0AndCharsetEscapes() {
        VtParser parser(5, 40);
        // Standard sgr0 reset is \E(B\E[m
        // Feed Bold "HELLO" followed by \E(B\E[m followed by "WORLD"
        parser.feed("\x1B[1mHELLO\x1B(B\x1B[mWORLD");

        const TerminalLine& line0 = parser.getScreenLine(0);

        // First 5 characters must be "HELLO" with Bold
        QCOMPARE(line0[0].codepoint, static_cast<char32_t>('H'));
        QVERIFY(line0[0].hasAttribute(Attr_Bold));

        // Character at index 5 MUST be 'W' (from "WORLD"), NOT stray 'B'!
        QCOMPARE(line0[5].codepoint, static_cast<char32_t>('W'));
        QVERIFY(!line0[5].hasAttribute(Attr_Bold)); // Bold is off!

        // Total chars: "HELLOWORLD" (10 characters)
        QCOMPARE(line0[9].codepoint, static_cast<char32_t>('D'));
        QCOMPARE(parser.cursorCol(), 10);
    }

    void testKittyKeyboardPrefixAndCsiPrefixes() {
        VtParser parser(24, 80);
        // Move to col 39
        parser.feed("\x1B[39C");
        QCOMPARE(parser.cursorCol(), 39);

        // Fish shell sends \x1B[=5u (Kitty progressive keyboard enhancement)
        // This must NOT be treated as ANSI.SYS cursor restore (which would reset col to 0)
        parser.feed("\x1B[=5u");
        QCOMPARE(parser.cursorCol(), 39);

        // \x1B[=0u must also not reset cursor
        parser.feed("\x1B[=0u");
        QCOMPARE(parser.cursorCol(), 39);

        // \x1B[>4;1m (modifyOtherKeys) must not reset or affect SGR attributes
        parser.feed("\x1B[>4;1m");
        QCOMPARE(parser.cursorCol(), 39);

        // Query Kitty keyboard protocol: \x1B[?u should respond with \x1B[?0u
        bool gotResponse = false;
        QByteArray responseData;
        connect(&parser, &VtParser::responseRequired, [&](const QByteArray& resp) {
            gotResponse = true;
            responseData = resp;
        });
        parser.feed("\x1B[?u");
        QVERIFY(gotResponse);
        QCOMPARE(responseData, QByteArray("\x1B[?0u"));
    }
};

QTEST_MAIN(TestVtParser)
#include "test_vtparser.moc"

