#include <QCoreApplication>
#include <QTest>
#include <QSignalSpy>
#include "../src/terminal/VtParser.h"
#include "../src/terminal/TerminalWidget.h"

using namespace NiceTerm;

class TestTuiAndControlKeys : public QObject {
    Q_OBJECT
private slots:
    void testCprResponse() {
        VtParser parser(24, 80);
        QSignalSpy spy(&parser, &VtParser::responseRequired);

        // Feed CPR query \x1B[6n at (0, 0)
        parser.feed("\x1B[6n");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[1;1R"));

        // Move cursor to row 12, col 35 (1-based: 13, 36)
        parser.feed("\x1B[13;36H");
        spy.clear();
        parser.feed("\x1B[6n");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[13;36R"));
    }

    void testDeviceAttributes() {
        VtParser parser(24, 80);
        QSignalSpy spy(&parser, &VtParser::responseRequired);

        // Feed primary DA query \x1B[c
        parser.feed("\x1B[c");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[?1;2c"));

        // Feed secondary DA query \x1B[>c
        spy.clear();
        parser.feed("\x1B[>c");
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toByteArray().startsWith("\x1B[>0;"));
    }

    void testChaAndVpa() {
        VtParser parser(24, 80);
        // \x1B[45G moves to column 45 (0-based: 44)
        parser.feed("\x1B[45G");
        QCOMPARE(parser.cursorCol(), 44);

        // \x1B[10d moves to row 10 (0-based: 9)
        parser.feed("\x1B[10d");
        QCOMPARE(parser.cursorRow(), 9);

        // \x1B[2E moves cursor down 2 lines and column to 0
        parser.feed("\x1B[2E");
        QCOMPARE(parser.cursorRow(), 11);
        QCOMPARE(parser.cursorCol(), 0);
    }

    void testInsertAndDeleteLines() {
        VtParser parser(5, 10);
        parser.feed("LINE0\r\nLINE1\r\nLINE2\r\nLINE3\r\nLINE4");

        // Position cursor at line 1 (1-based: 2)
        parser.feed("\x1B[2;1H");
        // Insert 1 line (\x1B[1L)
        parser.feed("\x1B[1L");

        // Line 1 should now be blank, LINE1 shifted to line 2, LINE2 to line 3
        const TerminalLine& line1 = parser.getScreenLine(1);
        QCOMPARE(line1[0].codepoint, static_cast<char32_t>(' '));
        const TerminalLine& line2 = parser.getScreenLine(2);
        QCOMPARE(line2[0].codepoint, static_cast<char32_t>('L'));
        QCOMPARE(line2[4].codepoint, static_cast<char32_t>('1'));

        // Delete 1 line at line 1 (\x1B[1M)
        parser.feed("\x1B[1M");
        const TerminalLine& line1_restored = parser.getScreenLine(1);
        QCOMPARE(line1_restored[4].codepoint, static_cast<char32_t>('1'));
    }

    void testInsertAndDeleteCharacters() {
        VtParser parser(5, 10);
        parser.feed("ABCDE");
        // Move cursor to col 1 (at 'B')
        parser.feed("\x1B[1;2H");
        // Insert 2 spaces (\x1B[2@)
        parser.feed("\x1B[2@");

        const TerminalLine& line = parser.getScreenLine(0);
        QCOMPARE(line[0].codepoint, static_cast<char32_t>('A'));
        QCOMPARE(line[1].codepoint, static_cast<char32_t>(' '));
        QCOMPARE(line[2].codepoint, static_cast<char32_t>(' '));
        QCOMPARE(line[3].codepoint, static_cast<char32_t>('B'));
        QCOMPARE(line[4].codepoint, static_cast<char32_t>('C'));

        // Delete 2 characters at col 1 (\x1B[2P)
        parser.feed("\x1B[2P");
        const TerminalLine& line_after_del = parser.getScreenLine(0);
        QCOMPARE(line_after_del[1].codepoint, static_cast<char32_t>('B'));
    }

    void testAlternateScreenBuffer() {
        VtParser parser(5, 10);
        parser.feed("PRIMARY_TXT");
        parser.feed("\x1B[1;5H"); // Cursor at col 4

        // Switch to alternate screen buffer (\x1B[?1049h)
        parser.feed("\x1B[?1049h");
        const TerminalLine& altLine0 = parser.getScreenLine(0);
        // Alt screen must be clean
        QCOMPARE(altLine0[0].codepoint, static_cast<char32_t>(' '));

        parser.feed("ALT_TXT");

        // Exit alternate screen buffer (\x1B[?1049l)
        parser.feed("\x1B[?1049l");
        const TerminalLine& primLine0 = parser.getScreenLine(0);
        // Primary text and cursor should be restored
        QCOMPARE(primLine0[0].codepoint, static_cast<char32_t>('P'));
        QCOMPARE(primLine0[7].codepoint, static_cast<char32_t>('_'));
        QCOMPARE(parser.cursorCol(), 4);
    }

    void testControlKeysAndModifiers() {
        TerminalWidget widget;
        QSignalSpy sendSpy(&widget, &TerminalWidget::sendData);

        // 1. Alt+f -> \x1B + f
        QKeyEvent altF(QEvent::KeyPress, Qt::Key_F, Qt::AltModifier, "f");
        QCoreApplication::sendEvent(&widget, &altF);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B" "f"));

        // 2. Ctrl+Left -> \x1B[1;5D (word jump)
        QKeyEvent ctrlLeft(QEvent::KeyPress, Qt::Key_Left, Qt::ControlModifier);
        QCoreApplication::sendEvent(&widget, &ctrlLeft);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[1;5D"));

        // 3. Ctrl+Right -> \x1B[1;5C
        QKeyEvent ctrlRight(QEvent::KeyPress, Qt::Key_Right, Qt::ControlModifier);
        QCoreApplication::sendEvent(&widget, &ctrlRight);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[1;5C"));

        // 4. Shift+Up -> \x1B[1;2A
        QKeyEvent shiftUp(QEvent::KeyPress, Qt::Key_Up, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &shiftUp);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[1;2A"));

        // 5. Shift+F5 -> \x1B[15;2~
        QKeyEvent shiftF5(QEvent::KeyPress, Qt::Key_F5, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &shiftF5);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[15;2~"));

        // 6. F10 -> \x1B[21~
        QKeyEvent f10(QEvent::KeyPress, Qt::Key_F10, Qt::NoModifier);
        QCoreApplication::sendEvent(&widget, &f10);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[21~"));

        // 7. Ctrl+Space -> \x00
        QKeyEvent ctrlSpace(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier);
        QCoreApplication::sendEvent(&widget, &ctrlSpace);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\0", 1));

        // 8. DECCKM mode active: Arrow Up -> \x1BOA
        widget.appendData("\x1B[?1h"); // Enable DECCKM
        QKeyEvent arrowUp(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QCoreApplication::sendEvent(&widget, &arrowUp);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1BOA"));

        // 9. Tab key for shell auto-completion -> \t
        QKeyEvent tabKey(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
        QCoreApplication::sendEvent(&widget, &tabKey);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\t"));

        // 10. Backtab (Shift+Tab) -> \x1B[Z
        QKeyEvent backTab(QEvent::KeyPress, Qt::Key_Backtab, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &backTab);
        QCOMPARE(sendSpy.count(), 1);
        QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray("\x1B[Z"));
    }

    void testShortcutOverrideAndTerminalPrecedence() {
        TerminalWidget widget;
        QSignalSpy sendSpy(&widget, &TerminalWidget::sendData);

        // 1. Verify that pure Ctrl keys (Ctrl+L, Ctrl+C, Ctrl+T, Ctrl+W, Ctrl+O, Ctrl+B)
        // are overridden so Qt does NOT trigger window application shortcuts.
        struct Case {
            int key;
            char expectedByte;
        };
        QList<Case> cases = {
            { Qt::Key_L, '\x0C' }, // Clear screen
            { Qt::Key_C, '\x03' }, // SIGINT
            { Qt::Key_T, '\x14' }, // Transpose chars in bash
            { Qt::Key_W, '\x17' }, // Backward kill word in bash
            { Qt::Key_O, '\x0F' }, // Operate and get next in bash
            { Qt::Key_B, '\x02' }, // Backward char in bash
            { Qt::Key_A, '\x01' }, // Beginning of line in bash
            { Qt::Key_E, '\x05' }, // End of line in bash
            { Qt::Key_D, '\x04' }, // EOF in bash
            { Qt::Key_Z, '\x1A' }  // Suspend
        };

        for (const auto& c : cases) {
            // Test ShortcutOverride event
            QKeyEvent overrideEv(QEvent::ShortcutOverride, c.key, Qt::ControlModifier);
            QCoreApplication::sendEvent(&widget, &overrideEv);
            QVERIFY2(overrideEv.isAccepted(), QString("Key %1 should be accepted in ShortcutOverride").arg(c.key).toUtf8());

            // Test KeyPress delivery to shell
            QKeyEvent pressEv(QEvent::KeyPress, c.key, Qt::ControlModifier);
            QCoreApplication::sendEvent(&widget, &pressEv);
            QCOMPARE(sendSpy.count(), 1);
            QCOMPARE(sendSpy.takeFirst().at(0).toByteArray(), QByteArray(1, c.expectedByte));
        }

        // 2. Verify that dedicated application shortcuts (Ctrl+Shift+T, Ctrl+Shift+W, Alt+L)
        // are NOT overridden by TerminalWidget, allowing them to bubble up to MainWindow actions.
        QKeyEvent evCtrlShiftT(QEvent::ShortcutOverride, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &evCtrlShiftT);
        QVERIFY(!evCtrlShiftT.isAccepted());

        QKeyEvent evCtrlShiftW(QEvent::ShortcutOverride, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &evCtrlShiftW);
        QVERIFY(!evCtrlShiftW.isAccepted());

        QKeyEvent evCtrlShiftD(QEvent::ShortcutOverride, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::sendEvent(&widget, &evCtrlShiftD);
        QVERIFY(!evCtrlShiftD.isAccepted());

        QKeyEvent evAltL(QEvent::ShortcutOverride, Qt::Key_L, Qt::AltModifier);
        QCoreApplication::sendEvent(&widget, &evAltL);
        QVERIFY(!evAltL.isAccepted());
    }
};

QTEST_MAIN(TestTuiAndControlKeys)
#include "test_tui_and_control_keys.moc"
