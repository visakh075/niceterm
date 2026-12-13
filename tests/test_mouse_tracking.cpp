#include <QCoreApplication>
#include <QTest>
#include <QSignalSpy>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QFocusEvent>
#include "../src/terminal/VtParser.h"
#include "../src/terminal/TerminalWidget.h"

using namespace NiceTerm;

class TestMouseTracking : public QObject {
    Q_OBJECT
private slots:
    void testMouseTrackingModes() {
        VtParser parser(24, 80);
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::None);
        QCOMPARE(parser.mouseFormat(), MouseFormat::LegacyX10);
        QCOMPARE(parser.isFocusReporting(), false);
        QCOMPARE(parser.isAlternateScroll(), true);

        // X10 mouse tracking (CSI ? 9 h)
        parser.feed("\x1B[?9h");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::X10);
        parser.feed("\x1B[?9l");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::None);

        // Normal tracking (CSI ? 1000 h)
        parser.feed("\x1B[?1000h");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::Normal);

        // Button-event tracking (CSI ? 1002 h)
        parser.feed("\x1B[?1002h");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::ButtonEvent);

        // Any-event tracking (CSI ? 1003 h)
        parser.feed("\x1B[?1003h");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::AnyEvent);

        // Disable tracking
        parser.feed("\x1B[?1000l");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::None);

        // Batched parameters: Mode 1002 + 1006 SGR (CSI ? 1002 ; 1006 h)
        parser.feed("\x1B[?1002;1006h");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::ButtonEvent);
        QCOMPARE(parser.mouseFormat(), MouseFormat::Sgr);

        // Focus reporting (CSI ? 1004 h / l)
        parser.feed("\x1B[?1004h");
        QCOMPARE(parser.isFocusReporting(), true);
        parser.feed("\x1B[?1004l");
        QCOMPARE(parser.isFocusReporting(), false);

        // Alternate scroll (CSI ? 1007 h / l)
        parser.feed("\x1B[?1007l");
        QCOMPARE(parser.isAlternateScroll(), false);
        parser.feed("\x1B[?1007h");
        QCOMPARE(parser.isAlternateScroll(), true);

        // Reset via RIS (ESC c)
        parser.feed("\x1B" "c");
        QCOMPARE(parser.mouseTracking(), MouseTrackingMode::None);
        QCOMPARE(parser.mouseFormat(), MouseFormat::LegacyX10);
        QCOMPARE(parser.isFocusReporting(), false);
    }

    void testSgrMouseClickAndRelease() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable Normal Tracking (1000) and SGR Format (1006)
        widget.appendData("\x1B[?1000;1006h");
        QCOMPARE(widget.parser()->mouseTracking(), MouseTrackingMode::Normal);
        QCOMPARE(widget.parser()->mouseFormat(), MouseFormat::Sgr);

        // Press Left button at (0, 0) -> cell (1, 1)
        QPoint pos(5, 5);
        QMouseEvent pressEvent(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &pressEvent);

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[<0;1;1M"));

        // Release Left button at (0, 0)
        spy.clear();
        QMouseEvent releaseEvent(QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &releaseEvent);

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[<0;1;1m"));

        // Middle button press: cb = 1
        spy.clear();
        QMouseEvent midPress(QEvent::MouseButtonPress, pos, Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &midPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[<1;1;1M"));

        // Right button press: cb = 2
        spy.clear();
        QMouseEvent rightPress(QEvent::MouseButtonPress, pos, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &rightPress);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[<2;1;1M"));
    }

    void testSgrModifiersAndMotion() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable Button-event Tracking (1002) and SGR Format (1006)
        widget.appendData("\x1B[?1002;1006h");
        QCOMPARE(widget.parser()->mouseTracking(), MouseTrackingMode::ButtonEvent);
        QCOMPARE(widget.parser()->mouseFormat(), MouseFormat::Sgr);

        // Click with Control modifier: cb = 0 + 16 = 16
        QPoint pos(10, 10);
        QMouseEvent ctrlPress(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
        QApplication::sendEvent(&widget, &ctrlPress);
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toByteArray().startsWith("\x1B[<16;"));

        // Click with Alt modifier: cb = 0 + 8 = 8
        spy.clear();
        QMouseEvent altPress(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(&widget, &altPress);
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toByteArray().startsWith("\x1B[<8;"));

        // Drag motion with Left button held: cb = 0 + 32 = 32
        spy.clear();
        QPoint newPos(120, 80);
        QMouseEvent dragMove(QEvent::MouseMove, newPos, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &dragMove);
        QCOMPARE(spy.count(), 1);
        QByteArray dragData = spy.at(0).at(0).toByteArray();
        QVERIFY(dragData.startsWith("\x1B[<32;"));
        QVERIFY(dragData.endsWith("M"));
    }

    void testSgrWheelReporting() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable Normal Tracking (1000) and SGR (1006)
        widget.appendData("\x1B[?1000;1006h");

        // Wheel Up: cb = 64
        QPoint pos(20, 20);
        QWheelEvent wheelUp(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, 120),
                            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &wheelUp);
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toByteArray().startsWith("\x1B[<64;"));

        // Wheel Down: cb = 65
        spy.clear();
        QWheelEvent wheelDown(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, -120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &wheelDown);
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toByteArray().startsWith("\x1B[<65;"));
    }

    void testUniversalShiftBypass() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable tracking
        widget.appendData("\x1B[?1000;1006h");

        // Shift+Click: must bypass mouse reporting (no sendData emitted)
        QPoint pos(30, 30);
        QMouseEvent shiftPress(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
        QApplication::sendEvent(&widget, &shiftPress);

        // Expect ZERO escape codes emitted to backend
        QCOMPARE(spy.count(), 0);

        // Shift+Release: must also not emit escape codes
        QMouseEvent shiftRelease(QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
        QApplication::sendEvent(&widget, &shiftRelease);
        QCOMPARE(spy.count(), 0);

        // Shift+Wheel: must also bypass tracking and scroll local buffer
        QWheelEvent shiftWheel(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, 120),
                               Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &shiftWheel);
        QCOMPARE(spy.count(), 0);
    }

    void testLegacyX10Encoding() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable Normal Tracking (1000) with default Legacy X10 format
        widget.appendData("\x1B[?1000h");
        QCOMPARE(widget.parser()->mouseTracking(), MouseTrackingMode::Normal);
        QCOMPARE(widget.parser()->mouseFormat(), MouseFormat::LegacyX10);

        // Press Left button at (0, 0) -> cell (1, 1)
        // cb = 0 -> ' ' (32), cx = 1 -> '!' (33), cy = 1 -> '!' (33)
        QPoint pos(5, 5);
        QMouseEvent press(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &press);

        QCOMPARE(spy.count(), 1);
        QByteArray pressData = spy.at(0).at(0).toByteArray();
        QCOMPARE(pressData.size(), 6); // \x1B [ M <cb> <cx> <cy>
        QCOMPARE(pressData.at(0), '\x1B');
        QCOMPARE(pressData.at(1), '[');
        QCOMPARE(pressData.at(2), 'M');
        QCOMPARE(pressData.at(3), static_cast<char>(32));
        QCOMPARE(pressData.at(4), static_cast<char>(33));
        QCOMPARE(pressData.at(5), static_cast<char>(33));

        // Release: cb = 3 -> '#' (35)
        spy.clear();
        QMouseEvent release(QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &release);

        QCOMPARE(spy.count(), 1);
        QByteArray relData = spy.at(0).at(0).toByteArray();
        QCOMPARE(relData.at(3), static_cast<char>(35));
    }

    void testAlternateScrollWheelFallback() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enter Alternate Screen (e.g. less / man / git log) with NO mouse tracking enabled
        widget.appendData("\x1B[?1049h");
        QCOMPARE(widget.parser()->isUsingAltScreen(), true);
        QCOMPARE(widget.parser()->mouseTracking(), MouseTrackingMode::None);
        QCOMPARE(widget.parser()->isAlternateScroll(), true);

        // Wheel Up: sends 3x Cursor Up (\x1B[A)
        QPoint pos(50, 50);
        QWheelEvent wheelUp(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, 120),
                            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &wheelUp);

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[A\x1B[A\x1B[A"));

        // Wheel Down: sends 3x Cursor Down (\x1B[B)
        spy.clear();
        QWheelEvent wheelDown(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, -120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &wheelDown);

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[B\x1B[B\x1B[B"));
    }

    void testFocusReportingEvents() {
        TerminalWidget widget;
        widget.resize(800, 480);
        QSignalSpy spy(&widget, &TerminalWidget::sendData);

        // Enable Focus Reporting (Mode 1004)
        widget.appendData("\x1B[?1004h");
        QCOMPARE(widget.parser()->isFocusReporting(), true);

        // Focus In -> \x1B[I
        QFocusEvent focusIn(QEvent::FocusIn);
        QApplication::sendEvent(&widget, &focusIn);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[I"));

        // Focus Out -> \x1B[O
        spy.clear();
        QFocusEvent focusOut(QEvent::FocusOut);
        QApplication::sendEvent(&widget, &focusOut);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toByteArray(), QByteArray("\x1B[O"));
    }

    void testTouchpadFractionalScroll() {
        TerminalWidget widget;
        widget.resize(800, 480);

        // Populate scrollback with 100 lines
        for (int i = 0; i < 100; ++i) {
            widget.appendData(QByteArray("Line ") + QByteArray::number(i) + "\r\n");
        }
        QVERIFY(widget.parser()->scrollbackCount() > 10);

        QPoint pos(50, 50);
        // Send two small touchpad deltas (20 + 20 = 40 -> 1 line)
        QWheelEvent smallUp1(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, 20),
                             Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QWheelEvent smallUp2(QPointF(pos), QPointF(pos), QPoint(0, 0), QPoint(0, 20),
                             Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &smallUp1);
        QApplication::sendEvent(&widget, &smallUp2);

        // Verify scrollbar moved up by 1 line from bottom
        int maxVal = widget.findChild<QScrollBar*>()->maximum();
        int curVal = widget.findChild<QScrollBar*>()->value();
        QCOMPARE(maxVal - curVal, 1);

        // Send a pixelDelta-only event (when angleDelta is 0)
        QWheelEvent pixelUp(QPointF(pos), QPointF(pos), QPoint(0, 32), QPoint(0, 0),
                            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &pixelUp);
        QVERIFY(widget.findChild<QScrollBar*>()->value() < curVal);
    }
};

QTEST_MAIN(TestMouseTracking)
#include "test_mouse_tracking.moc"
