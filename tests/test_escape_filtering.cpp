#include <QCoreApplication>
#include <QTest>
#include <QElapsedTimer>
#include <QSignalSpy>
#include "../src/terminal/VtParser.h"

using namespace NiceTerm;

class TestEscapeFiltering : public QObject {
    Q_OBJECT
private slots:
    void testCharsetSelectorFiltering() {
        VtParser parser(10, 40);

        // Feed US-ASCII reset: ESC ( B
        parser.feed("\x1B(B");
        QCOMPARE(parser.cursorCol(), 0);
        QCOMPARE(parser.cursorRow(), 0);
        const TerminalLine& line0 = parser.getScreenLine(0);
        QCOMPARE(line0[0].codepoint, static_cast<char32_t>(' ')); // No 'B' leaked

        // Switch to DEC Line Drawing: ESC ( 0
        parser.feed("\x1B(0");
        QCOMPARE(parser.cursorCol(), 0);
        // Feeding 'q' should now produce horizontal line 0x2500 (─)
        parser.feed("q");
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(0x2500));
        QCOMPARE(parser.cursorCol(), 1);

        // Switch back to US-ASCII: ESC ( B
        parser.feed("\x1B(B");
        parser.feed("q");
        // Feeding 'q' now produces literal 'q'
        QCOMPARE(parser.getScreenLine(0)[1].codepoint, static_cast<char32_t>('q'));
        QCOMPARE(parser.cursorCol(), 2);

        // Test ESC ) B, ESC # 8, ESC % G
        parser.feed("\x1B)B\x1B#8\x1B%G");
        // Ensure no stray 'B', '8', or 'G' printed
        QCOMPARE(parser.cursorCol(), 2);
    }

    void testShiftOutShiftIn() {
        VtParser parser(10, 40);

        // 0x0E (SO - Shift Out) -> Alternate line drawing
        parser.feed("\x0E");
        parser.feed("q");
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(0x2500));

        // 0x0F (SI - Shift In) -> Normal US-ASCII
        parser.feed("\x0F");
        parser.feed("q");
        QCOMPARE(parser.getScreenLine(0)[1].codepoint, static_cast<char32_t>('q'));
    }

    void testCursorShapeDECSCUSR() {
        VtParser parser(10, 40);
        QSignalSpy spy(&parser, &VtParser::cursorStyleChanged);

        // 1: Blinking block
        parser.feed("\x1B[1 q");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString("Block"));

        // 2: Steady block
        parser.feed("\x1B[2 q");
        QCOMPARE(spy.count(), 1);
        auto args2 = spy.takeFirst();
        QCOMPARE(args2.at(0).toString(), QString("Block"));
        QCOMPARE(args2.at(1).toBool(), false);

        // 3: Blinking underline
        parser.feed("\x1B[3 q");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString("Underline"));

        // 4: Steady underline
        parser.feed("\x1B[4 q");
        QCOMPARE(spy.count(), 1);
        auto args4 = spy.takeFirst();
        QCOMPARE(args4.at(0).toString(), QString("Underline"));
        QCOMPARE(args4.at(1).toBool(), false);

        // 5: Blinking bar
        parser.feed("\x1B[5 q");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString("Bar"));

        // 6: Steady bar
        parser.feed("\x1B[6 q");
        QCOMPARE(spy.count(), 1);
        auto args6 = spy.takeFirst();
        QCOMPARE(args6.at(0).toString(), QString("Bar"));
        QCOMPARE(args6.at(1).toBool(), false);

        // Verify that NO 'q' character was leaked to screen!
        QCOMPARE(parser.cursorCol(), 0);
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(' '));
    }

    void testSemanticShellIntegrationOSC133() {
        VtParser parser(10, 40);

        // Starship and iTerm2 shell integration emit:
        // OSC 133 ; A BEL (Prompt start)
        // OSC 133 ; B BEL (Command start)
        // OSC 133 ; C BEL (Command executed)
        // OSC 133 ; D BEL (Command finished)
        parser.feed("\x1B]133;A\x07");
        parser.feed("\x1B]133;B\x07");
        parser.feed("\x1B]133;C\x07");
        parser.feed("\x1B]133;D\x07");

        // Verify screen remains blank, no 'A', 'B', 'C', or 'D' printed!
        QCOMPARE(parser.cursorCol(), 0);
        QCOMPARE(parser.cursorRow(), 0);
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(' '));

        // Also test ST-terminated OSC 133
        parser.feed("\x1B]133;A\x1B\\");
        QCOMPARE(parser.cursorCol(), 0);
    }

    void testOscCurrentWorkingDirectory() {
        VtParser parser(10, 40);
        QSignalSpy spy(&parser, &VtParser::currentDirectoryChanged);

        parser.feed("\x1B]7;file://hostname/home/user/project\x07");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toString(), QString("/home/user/project"));
        QCOMPARE(parser.currentDirectory(), QString("/home/user/project"));

        // Verify no directory text leaked to screen
        QCOMPARE(parser.cursorCol(), 0);
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(' '));
    }

    void testOscHyperlinks() {
        VtParser parser(10, 40);

        // OSC 8 ;; url ST text OSC 8 ;; ST
        parser.feed("\x1B]8;;https://github.com/visakh075\x1B\\ClickHere\x1B]8;;\x1B\\");

        // Only "ClickHere" should be rendered on screen, url must be completely filtered
        QString text;
        const TerminalLine& line = parser.getScreenLine(0);
        for (int i = 0; i < 9; ++i) {
            text.append(QChar(static_cast<ushort>(line[i].codepoint)));
        }
        QCOMPARE(text, QString("ClickHere"));
        QCOMPARE(parser.cursorCol(), 9);
    }

    void testOsc52ClipboardWrite() {
        VtParser parser(10, 40);
        QSignalSpy spy(&parser, &VtParser::clipboardWriteRequested);

        // "Hello NiceTerm" base64 is SGVsbG8gTmljZVRlcm0=
        parser.feed("\x1B]52;c;SGVsbG8gTmljZVRlcm0=\x07");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toString(), QString("Hello NiceTerm"));
        QCOMPARE(parser.cursorCol(), 0);
    }

    void testRepeatPrecedingCharacterREP() {
        VtParser parser(10, 40);

        // Print 'Z' then repeat 5 times via CSI 5 b
        parser.feed("Z\x1B[5b");

        // Screen should have 6 'Z's (1 initial + 5 repeats)
        const TerminalLine& line = parser.getScreenLine(0);
        for (int i = 0; i < 6; ++i) {
            QCOMPARE(line[i].codepoint, static_cast<char32_t>('Z'));
        }
        QCOMPARE(line[6].codepoint, static_cast<char32_t>(' '));
        QCOMPARE(parser.cursorCol(), 6);
    }

    void testWindowManipulation() {
        VtParser parser(24, 80);
        QSignalSpy spy(&parser, &VtParser::responseRequired);

        // Save window title on stack: CSI 22 ; 0 t (used by bash/zsh/tmux)
        // Restore window title: CSI 23 ; 0 t
        parser.feed("\x1B[22;0t\x1B[23;0t");

        // Verify no stray 't' leaked onto screen
        QCOMPARE(parser.cursorCol(), 0);
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>(' '));

        // Request terminal size in characters: CSI 18 t
        parser.feed("\x1B[18t");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toByteArray(), QByteArray("\x1B[8;24;80t"));
    }

    void testTabulationAndBackTab() {
        VtParser parser(10, 80);

        // Col starts at 0
        QCOMPARE(parser.cursorCol(), 0);

        // CSI 1 I -> forward tab to col 8
        parser.feed("\x1B[1I");
        QCOMPARE(parser.cursorCol(), 8);

        // CSI 2 I -> forward tab 2 stops to col 24
        parser.feed("\x1B[2I");
        QCOMPARE(parser.cursorCol(), 24);

        // CSI 1 Z -> back tab to col 16
        parser.feed("\x1B[1Z");
        QCOMPARE(parser.cursorCol(), 16);

        // CSI 2 Z -> back tab 2 stops to col 0
        parser.feed("\x1B[2Z");
        QCOMPARE(parser.cursorCol(), 0);
    }

    void testCancellation() {
        VtParser parser(10, 40);

        // Partial escape sequence interrupted by CAN (0x18)
        // \x1B [ then 0x18 then 'A'
        // Since CAN aborts the sequence, 'A' should be inserted as regular text,
        // rather than executing CSI A (CUU).
        QByteArray data;
        data.append("\x1B[");
        data.append(static_cast<char>(0x18)); // CAN
        data.append("A");
        parser.feed(data);

        QCOMPARE(parser.cursorCol(), 1);
        QCOMPARE(parser.getScreenLine(0)[0].codepoint, static_cast<char32_t>('A'));
    }

    void testBracketedPasteAndAutoWrapModes() {
        VtParser parser(5, 10);

        // Bracketed paste
        QCOMPARE(parser.isBracketedPasteMode(), false);
        parser.feed("\x1B[?2004h");
        QCOMPARE(parser.isBracketedPasteMode(), true);
        parser.feed("\x1B[?2004l");
        QCOMPARE(parser.isBracketedPasteMode(), false);

        // Auto-wrap mode
        QCOMPARE(parser.isAutoWrap(), true);
        parser.feed("\x1B[?7l");
        QCOMPARE(parser.isAutoWrap(), false);

        // Fill line without wrap
        parser.feed("0123456789EXTRA");
        // In no-wrap mode, cursor should be clamped at last col (col 9) and stay on row 0
        QCOMPARE(parser.cursorRow(), 0);
        QCOMPARE(parser.cursorCol(), 9);

        // Re-enable auto-wrap
        parser.feed("\x1B[?7h");
        QCOMPARE(parser.isAutoWrap(), true);
    }

    void testEscapeFilteringHighThroughput() {
        VtParser parser(24, 80);
        QElapsedTimer timer;
        timer.start();

        // Feed 50,000 complex escape sequences (OSC 133 prompt markers, SGR truecolor, DECSCUSR, G0 reset)
        QByteArray chunk = "\x1B(B\x1B]133;A\x07\x1B[1;38;2;100;150;200mHello\x1B[0m\x1B]133;B\x07\x1B[6 q\r\n";
        for (int i = 0; i < 50000; ++i) {
            parser.feed(chunk);
        }

        qint64 elapsedMs = timer.elapsed();
        // 50,000 compound escape packets must process in under 1000ms
        QVERIFY(elapsedMs < 1000);
    }
};

QTEST_MAIN(TestEscapeFiltering)
#include "test_escape_filtering.moc"

