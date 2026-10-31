#include <QCoreApplication>
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include "../src/logging/SessionLogger.h"

using namespace NiceTerm;

class TestLogger : public QObject {
    Q_OBJECT
private slots:
    void testAnsiStripping() {
        QString withAnsi = "\033[1;32mNiceTerm Connected\033[0m \033[31mError 404\033[0m";
        QString stripped = SessionLogger::stripAnsiCodes(withAnsi);
        QCOMPARE(stripped, QString("NiceTerm Connected Error 404"));
    }

    void testFilenameGenerator() {
        QString pattern = "%Y%m%d_{session}_{host}.log";
        QString result = SessionLogger::generateLogFilename(pattern, "Core Switch", "192.168.1.1");
        QVERIFY(result.contains("Core_Switch"));
        QVERIFY(result.contains("192_168_1_1"));
        QVERIFY(result.endsWith(".log"));
    }

    void testPlainLogging() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString logPath = tempDir.path() + "/plain_test.log";

        SessionLogger logger;
        QVERIFY(logger.startLogging(logPath, LogMode::Plain, false));
        QVERIFY(logger.isLogging());

        QByteArray testData = "\033[1;34m[INFO]\033[0m System ready.\r\n";
        logger.logData(testData);
        logger.stopLogging();
        QVERIFY(!logger.isLogging());

        QFile file(logPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString content = QString::fromUtf8(file.readAll());
        file.close();

        QCOMPARE(content, QString("[INFO] System ready.\r\n"));
    }

    void testTimestampedLogging() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString logPath = tempDir.path() + "/timestamp_test.log";

        SessionLogger logger;
        QVERIFY(logger.startLogging(logPath, LogMode::Timestamped, false));

        logger.logData("Hello World\nSecond Line\n");
        logger.stopLogging();

        QFile file(logPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString content = QString::fromUtf8(file.readAll());
        file.close();

        QStringList lines = content.split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 2);
        QVERIFY(lines[0].startsWith("["));
        QVERIFY(lines[0].contains("Hello World"));
        QVERIFY(lines[1].startsWith("["));
        QVERIFY(lines[1].contains("Second Line"));
    }
};

QTEST_MAIN(TestLogger)
#include "test_logger.moc"

