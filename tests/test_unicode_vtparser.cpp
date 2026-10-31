#include <QCoreApplication>
#include <QTest>
#include "../src/terminal/VtParser.h"
#include <QElapsedTimer>

using namespace NiceTerm;

class TestUnicodeVtParser : public QObject {
    Q_OBJECT
private slots:
    void testUtf8BoxDrawing() {
        VtParser parser(10, 40);
        // Box drawing: ┌─┐
        QByteArray box = QString("┌─┐\r\n│A│\r\n└─┘").toUtf8();
        parser.feed(box);

        const TerminalLine& line0 = parser.getScreenLine(0);
        QCOMPARE(line0[0].codepoint, static_cast<char32_t>(0x250C)); // ┌
        QCOMPARE(line0[1].codepoint, static_cast<char32_t>(0x2500)); // ─
        QCOMPARE(line0[2].codepoint, static_cast<char32_t>(0x2510)); // ┐

        const TerminalLine& line1 = parser.getScreenLine(1);
        QCOMPARE(line1[0].codepoint, static_cast<char32_t>(0x2502)); // │
        QCOMPARE(line1[1].codepoint, static_cast<char32_t>('A'));
        QCOMPARE(line1[2].codepoint, static_cast<char32_t>(0x2502)); // │
    }

    void testUtf8CjkWideChars() {
        VtParser parser(10, 40);
        // Chinese "你好" (U+4F60, U+597D)
        QByteArray cjk = QString("你好").toUtf8();
        parser.feed(cjk);

        const TerminalLine& line = parser.getScreenLine(0);
        // First char "你" at col 0 (width 2)
        QCOMPARE(line[0].codepoint, static_cast<char32_t>(0x4F60));
        QCOMPARE(line[0].width, 2);

        // Continuation cell at col 1
        QVERIFY(line[1].hasAttribute(Attr_WideContinuation));
        QCOMPARE(line[1].width, 0);

        // Second char "好" at col 2 (width 2)
        QCOMPARE(line[2].codepoint, static_cast<char32_t>(0x597D));
        QCOMPARE(line[2].width, 2);

        // Continuation cell at col 3
        QVERIFY(line[3].hasAttribute(Attr_WideContinuation));
        QCOMPARE(line[3].width, 0);

        // Cursor should have advanced by 4 columns
        QCOMPARE(parser.cursorCol(), 4);
    }

    void testUtf8Emoji() {
        VtParser parser(10, 40);
        // 🚀 (U+1F680)
        QByteArray emoji = QString::fromUtf8("🚀").toUtf8();
        parser.feed(emoji);

        const TerminalLine& line = parser.getScreenLine(0);
        QCOMPARE(line[0].codepoint, static_cast<char32_t>(0x1F680));
        QCOMPARE(line[0].width, 2);
        QVERIFY(line[1].hasAttribute(Attr_WideContinuation));
        QCOMPARE(parser.cursorCol(), 2);
    }

    void testChunkedUtf8Stream() {
        VtParser parser(10, 40);
        // 4-byte emoji 🚀 is: F0 9F 9A 80
        // Split across two feeds: [F0, 9F] then [9A, 80]
        QByteArray part1 = QByteArray::fromHex("F09F");
        QByteArray part2 = QByteArray::fromHex("9A80");

        parser.feed(part1);
        // Not inserted yet
        QCOMPARE(parser.cursorCol(), 0);

        parser.feed(part2);
        // Now completed and inserted!
        QCOMPARE(parser.cursorCol(), 2);
        const TerminalLine& line = parser.getScreenLine(0);
        QCOMPARE(line[0].codepoint, static_cast<char32_t>(0x1F680));
        QCOMPARE(line[0].width, 2);
    }

    void testWideCharRightMarginWrap() {
        // Line has 5 columns (cols 0, 1, 2, 3, 4)
        VtParser parser(5, 5);
        // Write 4 normal characters -> cursor at col 4 (last column)
        parser.feed("ABCD");
        QCOMPARE(parser.cursorCol(), 4);

        // Writing wide char "中" at col 4 cannot fit (needs 2 columns)
        // It must automatically wrap to line 1 col 0
        parser.feed(QString("中").toUtf8());

        // Line 0 col 4 remains empty/space
        const TerminalLine& line0 = parser.getScreenLine(0);
        QCOMPARE(line0[3].codepoint, static_cast<char32_t>('D'));

        // Line 1 col 0 has "中"
        const TerminalLine& line1 = parser.getScreenLine(1);
        QCOMPARE(line1[0].codepoint, static_cast<char32_t>(0x4E2D));
        QCOMPARE(line1[0].width, 2);
        QCOMPARE(parser.cursorRow(), 1);
        QCOMPARE(parser.cursorCol(), 2);
    }

    void testFastScrollbackThroughput() {
        VtParser parser(24, 80);
        parser.setMaxScrollback(5000);

        QElapsedTimer timer;
        timer.start();

        // Feed 10,000 lines of text
        QByteArray chunk = "Hello NiceTerm high performance terminal emulator benchmark line!\r\n";
        for (int i = 0; i < 10000; ++i) {
            parser.feed(chunk);
        }

        qint64 elapsedMs = timer.elapsed();
        QCOMPARE(parser.scrollbackCount(), 5000);
        // 10,000 lines should finish well under 1000ms with O(1) std::deque ring buffer
        QVERIFY(elapsedMs < 1000);
    }
};

QTEST_MAIN(TestUnicodeVtParser)
#include "test_unicode_vtparser.moc"

