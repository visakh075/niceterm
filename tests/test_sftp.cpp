#include <QApplication>
#include <QTest>
#include <QStandardItemModel>
#include <QPainter>
#include <QPixmap>
#include "../src/backend/SftpClient.h"
#include "../src/ui/SftpBrowserDialog.h"
#include "../src/core/AppConfig.h"

using namespace NiceTerm;

class TestSftp : public QObject {
    Q_OBJECT
private slots:
    void testFormatBytes() {
        QCOMPARE(SftpClient::formatBytes(0), QString("0 B"));
        QCOMPARE(SftpClient::formatBytes(512), QString("512 B"));
        QCOMPARE(SftpClient::formatBytes(1024), QString("1.0 KB"));
        QCOMPARE(SftpClient::formatBytes(1536), QString("1.5 KB"));
        QCOMPARE(SftpClient::formatBytes(1048576), QString("1.0 MB"));
        QCOMPARE(SftpClient::formatBytes(1073741824), QString("1.00 GB"));
    }

    void testTransferProgressFormatting() {
        TransferProgress p;
        p.id = "test-uuid-123";
        p.fileName = "backup.tar.gz";
        p.isUpload = true;
        p.bytesTransferred = 50 * 1024 * 1024;
        p.totalBytes = 100 * 1024 * 1024;
        p.speedBytesPerSec = 5.5 * 1024 * 1024;
        p.percent = 50;
        p.etaSeconds = 9;

        QCOMPARE(p.id, QString("test-uuid-123"));
        QCOMPARE(p.formattedSpeed(), QString("5.50 MB/s"));
        QCOMPARE(p.formattedEta(), QString("00:09"));
        QVERIFY(p.formattedSummary().contains("Uploading backup.tar.gz"));
        QVERIFY(p.formattedSummary().contains("5.50 MB/s"));
    }

    void testCleanRemotePath() {
        QCOMPARE(SftpClient::cleanRemotePath("/var/www", "html"), QString("/var/www/html"));
        QCOMPARE(SftpClient::cleanRemotePath("/var/www/", "html"), QString("/var/www/html"));
        QCOMPARE(SftpClient::cleanRemotePath("/var/www/html", ".."), QString("/var/www"));
        QCOMPARE(SftpClient::cleanRemotePath("/var", ".."), QString("/"));
        QCOMPARE(SftpClient::cleanRemotePath("/", ".."), QString("/"));
        QCOMPARE(SftpClient::cleanRemotePath("/home/user", "/etc/nginx"), QString("/etc/nginx"));
        QCOMPARE(SftpClient::cleanRemotePath("/home/user", "~"), QString("~"));
        QCOMPARE(SftpClient::cleanRemotePath("/home/user", "."), QString("/home/user"));
    }

    void testEscapeSftpPath() {
        QCOMPARE(SftpClient::escapeSftpPath("/var/www/file.txt"), QString("\"/var/www/file.txt\""));
        QCOMPARE(SftpClient::escapeSftpPath("/var/www/file with spaces.txt"), QString("\"/var/www/file with spaces.txt\""));
        QCOMPARE(SftpClient::escapeSftpPath("/var/www/file \"quote\".txt"), QString("\"/var/www/file \\\"quote\\\".txt\""));
        QCOMPARE(SftpClient::escapeSftpPath("C:\\Windows\\file.txt"), QString("\"C:\\\\Windows\\\\file.txt\""));
    }

    void testParseLsOutput() {
        QString sample =
            "sftp> cd \"/var/log\"\n"
            "Remote working directory: /var/log\n"
            "sftp> ls -l\n"
            "drwxr-xr-x    2 root     root         4096 Nov 14 11:00 nginx\n"
            "-rw-r--r--    1 root     root         1234 Jan 15  2025 syslog\n"
            "-rw-r--r--    1 user     group        5678 Oct 20 09:30 file with spaces.log\n"
            "lrwxrwxrwx    1 root     root           11 Nov 10 12:00 current.log -> syslog\n"
            "drwxr-xr-x    3 root     root         4096 Nov 12 08:00 apt\n";

        auto files = SftpClient::parseLsOutput(sample);
        QCOMPARE(files.size(), 5);

        // Directories must be sorted first, alphabetically: "apt", "nginx"
        QVERIFY(files[0].isDirectory);
        QCOMPARE(files[0].name, QString("apt"));

        QVERIFY(files[1].isDirectory);
        QCOMPARE(files[1].name, QString("nginx"));

        // Followed by regular files: "current.log", "file with spaces.log", "syslog"
        QVERIFY(!files[2].isDirectory);
        QVERIFY(files[2].isSymlink);
        QCOMPARE(files[2].name, QString("current.log"));
        QCOMPARE(files[2].target, QString("syslog"));

        QVERIFY(!files[3].isDirectory);
        QCOMPARE(files[3].name, QString("file with spaces.log"));
        QCOMPARE(files[3].size, 5678);

        QVERIFY(!files[4].isDirectory);
        QCOMPARE(files[4].name, QString("syslog"));
        QCOMPARE(files[4].size, 1234);
    }

    void testParseOpenSshLsOutput() {
        QString sample =
            "Attached to /usr/lib/openssh/sftp-server.\n"
            "sftp> pwd\n"
            "Remote working directory: /home/hermit/codebase\n"
            "sftp> ls -la\n"
            "drwxrwxr-x    ? hermit   hermit       4096 Nov 13 13:14 .\n"
            "dr-xr-xr-x    ? hermit   hermit         60 Nov 14 14:39 ..\n"
            "-rw-r--r--    ? hermit   hermit       1675 Nov 13 13:09 .drone.yml\n"
            "drwxrwxr-x    ? hermit   hermit       4096 Nov 14 14:37 .git\n"
            "-rw-r--r--    ? hermit   hermit       3873 Nov  3 22:34 CHANGELOG.md\n"
            "drwxrwxrwx    ? hermit   hermit       4096 Oct 31 15:57 build\n"
            "lrwxrwxrwx    ? hermit   hermit         12 Nov  3 22:34 link.txt -> CHANGELOG.md\n";

        auto files = SftpClient::parseLsOutput(sample);
        QCOMPARE(files.size(), 5);
        QVERIFY(files[0].isDirectory);
        QCOMPARE(files[0].name, QString(".git"));
        QVERIFY(files[1].isDirectory);
        QCOMPARE(files[1].name, QString("build"));
        QCOMPARE(files[2].name, QString(".drone.yml"));
        QCOMPARE(files[3].name, QString("CHANGELOG.md"));
        QCOMPARE(files[4].name, QString("link.txt"));
        QVERIFY(files[4].isSymlink);
        QCOMPARE(files[4].target, QString("CHANGELOG.md"));
    }

    void testResolveSftpBinary() {
        QString sftp = AppConfig::instance().resolveSftpBinary();
        QVERIFY(!sftp.isEmpty());
        QVERIFY(sftp.contains("sftp"));

        // Override with custom path
        QString custom = AppConfig::instance().resolveSftpBinary("/opt/openssh/bin/ssh");
        QCOMPARE(custom, QString("/opt/openssh/bin/sftp"));
    }

    void testPauseAndResumeState() {
        SftpClient client;
        QVERIFY(!client.isPaused());

        client.pauseTransfers();
        QVERIFY(client.isPaused());

        client.resumeTransfers();
        QVERIFY(!client.isPaused());
    }

    void testQueueUuidGeneration() {
        SftpClient client;
        // Pause queue so queued transfers don't immediately spawn processes during unit test
        client.pauseTransfers();

        QString id1 = client.downloadFile("/var/log/syslog", "/tmp", 1024, false);
        QString id2 = client.downloadFile("/var/log/auth.log", "/tmp", 2048, false);

        QVERIFY(!id1.isEmpty());
        QVERIFY(!id2.isEmpty());
        QVERIFY(id1 != id2);

        // Cancel specific task
        client.cancelTransfer(id1);
        client.cancelCurrentOperation();
    }

    void testTransferProgressDelegate() {
        TransferProgressDelegate delegate;
        QStyleOptionViewItem option;
        option.rect = QRect(0, 0, 200, 28);
        QSize sz = delegate.sizeHint(option, QModelIndex());
        QVERIFY(sz.height() >= 26);
        QVERIFY(sz.width() >= 160);

        // Test painting with QPainter onto a QPixmap
        QPixmap pixmap(200, 28);
        QPainter painter(&pixmap);
        QStandardItemModel model(1, 1);
        auto item = new QStandardItem();
        item->setData(45, Qt::UserRole);
        item->setData("450 MB / 1.0 GB (45%)", Qt::DisplayRole);
        item->setData("Transferring", Qt::UserRole + 1);
        model.setItem(0, 0, item);
        QModelIndex idx = model.index(0, 0);

        delegate.paint(&painter, option, idx);
        painter.end();
    }

    void testParseSftpProgressLine() {
        int pct = -1;
        qint64 bytes = -1;
        double speed = -1.0;
        int eta = -1;

        QVERIFY(SftpClient::parseSftpProgressLine(
            "backup.tar.gz                     42%   12MB   1.5MB/s   00:12 ETA",
            pct, bytes, speed, eta));
        QCOMPARE(pct, 42);
        QCOMPARE(bytes, qint64(12) * 1024 * 1024);
        QVERIFY(qAbs(speed - 1.5 * 1024.0 * 1024.0) < 1.0);
        QCOMPARE(eta, 12);

        QVERIFY(SftpClient::parseSftpProgressLine(
            "zero.bin                           0%    0     0.0KB/s   --:-- ETA",
            pct, bytes, speed, eta));
        QCOMPARE(pct, 0);
        QCOMPARE(bytes, qint64(0));
        QCOMPARE(speed, 0.0);
        QCOMPARE(eta, 0);

        QVERIFY(SftpClient::parseSftpProgressLine(
            "large.iso                         15%  512KB 128.0KB/s   01:02:03 ETA",
            pct, bytes, speed, eta));
        QCOMPARE(pct, 15);
        QCOMPARE(bytes, qint64(512) * 1024);
        QCOMPARE(eta, 3723);

        QVERIFY(SftpClient::parseSftpProgressLine(
            "stalled.bin                       60%   10MB   0.0KB/s - stalled -",
            pct, bytes, speed, eta));
        QCOMPARE(pct, 60);
        QCOMPARE(speed, 0.0);
        QCOMPARE(eta, 0);

        QVERIFY(SftpClient::parseSftpProgressLine(
            "done.zip                         100%   28MB   2.3MB/s   00:12    ",
            pct, bytes, speed, eta));
        QCOMPARE(pct, 100);
        QCOMPARE(bytes, qint64(28) * 1024 * 1024);
        QCOMPARE(eta, 0);

        QVERIFY(!SftpClient::parseSftpProgressLine("sftp> put \"done.zip\"", pct, bytes, speed, eta));
        QVERIFY(!SftpClient::parseSftpProgressLine("Uploading done.zip to /tmp/done.zip", pct, bytes, speed, eta));
    }
};

QTEST_MAIN(TestSftp)
#include "test_sftp.moc"
