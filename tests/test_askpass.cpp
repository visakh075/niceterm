#include <QCoreApplication>
#include <QTest>
#include <QProcess>
#include <QStandardPaths>
#include "../src/core/TotpGenerator.h"

using namespace NiceTerm;

class TestAskpass : public QObject {
    Q_OBJECT
private slots:
    void testAutoTotpAskpass() {
        QString rfcSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";
        QString askpassExe = QCoreApplication::applicationDirPath() + "/niceterm-askpass";

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("NICETERM_TOTP_SECRET", rfcSecret);
        env.insert("NICETERM_AUTO_2FA", "1");
        env.insert("NICETERM_SSH_USER", "hermit");
        env.insert("NICETERM_SSH_HOST", "delldeb.visakh075.com");
        proc.setProcessEnvironment(env);

        proc.start(askpassExe, QStringList() << "Verification code:");
        QVERIFY(proc.waitForFinished(3000));
        QCOMPARE(proc.exitCode(), 0);

        QString output = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        QCOMPARE(output.length(), 6);

        // Verify the code matches live TOTP generation
        QString expected = TotpGenerator::generateTotp(rfcSecret);
        QCOMPARE(output, expected);
    }

    void testSavedPasswordAutoSubmit() {
        QString askpassExe = QCoreApplication::applicationDirPath() + "/niceterm-askpass";
        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("NICETERM_SSH_PASSWORD", "SuperSecurePassword999!");
        env.insert("NICETERM_SSH_USER", "admin");
        env.insert("NICETERM_SSH_HOST", "192.168.1.1");
        proc.setProcessEnvironment(env);

        proc.start(askpassExe, QStringList() << "admin@192.168.1.1's password:");
        QVERIFY(proc.waitForFinished(3000));
        QCOMPARE(proc.exitCode(), 0);

        QString output = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        QCOMPARE(output, QString("SuperSecurePassword999!"));
    }

    void testAskpassThemeSync() {
        QString askpassExe = QCoreApplication::applicationDirPath() + "/niceterm-askpass";

        // Test with Nord Dark theme
        {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("NICETERM_THEME", "Nord Dark");
            env.insert("NICETERM_SSH_PASSWORD", "SecretNord123");
            env.insert("NICETERM_SSH_USER", "norduser");
            env.insert("NICETERM_SSH_HOST", "nord.host");
            proc.setProcessEnvironment(env);

            proc.start(askpassExe, QStringList() << "norduser@nord.host's password:");
            QVERIFY(proc.waitForFinished(3000));
            QCOMPARE(proc.exitCode(), 0);
            QCOMPARE(QString::fromUtf8(proc.readAllStandardOutput()).trimmed(), QString("SecretNord123"));
        }

        // Test with Arc Light theme
        {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("NICETERM_THEME", "Arc Light");
            env.insert("NICETERM_SSH_PASSWORD", "SecretArc456");
            env.insert("NICETERM_SSH_USER", "arcuser");
            env.insert("NICETERM_SSH_HOST", "arc.host");
            proc.setProcessEnvironment(env);

            proc.start(askpassExe, QStringList() << "arcuser@arc.host's password:");
            QVERIFY(proc.waitForFinished(3000));
            QCOMPARE(proc.exitCode(), 0);
            QCOMPARE(QString::fromUtf8(proc.readAllStandardOutput()).trimmed(), QString("SecretArc456"));
        }
    }
};

QTEST_MAIN(TestAskpass)
#include "test_askpass.moc"

