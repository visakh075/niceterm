#include <QCoreApplication>
#include <QTest>
#include <QSignalSpy>
#include "../src/backend/PtyProcess.h"

using namespace NiceTerm;

class TestPtyResize : public QObject {
    Q_OBJECT
private slots:
    void testPtyEcho() {
#ifdef Q_OS_WIN
        QSKIP("PTY resize tests require POSIX PTY environment");
#else
        PtyProcess pty;
        QSignalSpy readSpy(&pty, &PtyProcess::readyRead);
        QSignalSpy finishedSpy(&pty, &PtyProcess::finished);

        bool ok = pty.start("/bin/sh", QStringList() << "-c" << "echo 'PTY_ECHO_HELLO'", 24, 80);
        QVERIFY(ok);

        QVERIFY(finishedSpy.wait(3000));
        QVERIFY(!readSpy.isEmpty());

        QByteArray allData;
        for (const auto& signalArgs : readSpy) {
            allData.append(signalArgs.at(0).toByteArray());
        }
        QVERIFY(allData.contains("PTY_ECHO_HELLO"));
#endif
    }

    void testPtyDynamicResize() {
#ifdef Q_OS_WIN
        QSKIP("PTY dynamic resize tests require POSIX SIGWINCH");
#else
        PtyProcess pty;
        QSignalSpy readSpy(&pty, &PtyProcess::readyRead);

        // Child process that listens to SIGWINCH and prints the new geometry
        QString script = 
            "trap 'sz=$(stty size 2>/dev/null); echo \"WINCH_SZ:$sz\"' WINCH; "
            "echo 'READY'; "
            "sleep 2";

        bool ok = pty.start("/bin/sh", QStringList() << "-c" << script, 24, 80);
        QVERIFY(ok);

        // Wait for READY
        QTRY_VERIFY_WITH_TIMEOUT(
            [&]() {
                QByteArray cur;
                for (const auto& a : readSpy) cur.append(a.at(0).toByteArray());
                return cur.contains("READY");
            }(),
            2000
        );

        // Now dynamically resize to 55 rows, 130 cols!
        pty.resize(55, 130);

        // Verify that child receives SIGWINCH and outputs "WINCH_SZ:55 130"
        QTRY_VERIFY_WITH_TIMEOUT(
            [&]() {
                QByteArray cur;
                for (const auto& a : readSpy) cur.append(a.at(0).toByteArray());
                return cur.contains("WINCH_SZ:55 130") || cur.contains("55 130");
            }(),
            2000
        );

        pty.terminate();
#endif
    }
};

QTEST_MAIN(TestPtyResize)
#include "test_pty_resize.moc"

