#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include "../src/ui/TerminalComponent.h"
#include "../src/ui/TerminalPane.h"
#include "../src/backend/SshBackend.h"

using namespace NiceTerm;

class TestTerminalComponent : public QObject {
    Q_OBJECT
private slots:
    void testStandaloneInitializationAndConfig() {
        SessionConfig cfg;
        cfg.name = "Prod Bastion";
        cfg.protocol = "SSH";
        cfg.host = "bastion.example.com";
        cfg.port = 2222;
        cfg.username = "deploy";
        cfg.authType = "key";
        cfg.keyPath = "/home/user/.ssh/id_ed25519";
        cfg.totpSecret = "JBSWY3DPEHPK3PXP";

        TerminalComponent comp(cfg);
        comp.setUseGlobalConfig(false);
        comp.setAskpassBinary("/usr/local/bin/niceterm-askpass");

        QVERIFY(comp.terminalWidget() != nullptr);
        QVERIFY(comp.backend() != nullptr);
        QVERIFY(comp.logger() != nullptr);
        QVERIFY(!comp.useGlobalConfig());
        QCOMPARE(comp.config().keyPath, QString("/home/user/.ssh/id_ed25519"));
        QCOMPARE(comp.config().totpSecret, QString("JBSWY3DPEHPK3PXP"));
        QVERIFY(qobject_cast<SshBackend*>(comp.backend()) != nullptr);
    }

    void testMockSessionAndLogging() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QString logPath = tempDir.filePath("session.log");

        SessionConfig cfg;
        cfg.name = "Mock Test";
        cfg.protocol = "Mock";
        cfg.autoLog = false;

        TerminalComponent comp(cfg);
        comp.setUseGlobalConfig(false);

        QSignalSpy connectedSpy(&comp, &TerminalComponent::connected);
        QSignalSpy logStateSpy(&comp, &TerminalComponent::loggingStateChanged);

        QVERIFY(comp.startLogging(logPath, LogMode::Plain, false, "individual"));
        QVERIFY(comp.isLogging("individual"));
        QCOMPARE(comp.currentLogFile("individual"), logPath);

        comp.connectSession();
        QVERIFY(connectedSpy.wait(1000));
        QVERIFY(comp.isConnected());

        // Simulate backend output through the backend signal
        emit comp.backend()->dataReceived("\x1b[32mHello NiceTerm\x1b[0m\r\n");
        QCoreApplication::processEvents();

        comp.pauseLogging("individual");
        QVERIFY(comp.isPaused("individual"));
        emit comp.backend()->dataReceived("Paused Line\r\n");
        QCoreApplication::processEvents();

        comp.resumeLogging("individual");
        QVERIFY(!comp.isPaused("individual"));
        emit comp.backend()->dataReceived("Resumed Line\r\n");
        QCoreApplication::processEvents();

        comp.stopLogging("individual");
        QVERIFY(!comp.isLogging("individual"));
        QVERIFY(logStateSpy.count() >= 2);

        QFile f(logPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString content = QString::fromUtf8(f.readAll());
        QVERIFY(content.contains("Hello NiceTerm"));
        QVERIFY(!content.contains("\x1b[32m"));
        QVERIFY(!content.contains("Paused Line"));
        QVERIFY(content.contains("Resumed Line"));

        comp.disconnectSession();
        QVERIFY(!comp.isConnected());
    }

    void testAutoSubmit2FaPrompt() {
        SessionConfig cfg;
        cfg.name = "2FA Mock";
        cfg.protocol = "Mock";
        cfg.totpSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";
        cfg.autoSubmit2Fa = true;

        TerminalComponent comp(cfg);
        comp.setUseGlobalConfig(false);
        comp.connectSession();

        QSignalSpy authSpy(&comp, &TerminalComponent::authPromptDetected);
        emit comp.backend()->authPromptDetected("Verification code:", true);
        QCOMPARE(authSpy.count(), 1);
        QCOMPARE(authSpy.at(0).at(1).toBool(), true);
    }

    void testTerminalPaneWrapsComponent() {
        SessionConfig cfg;
        cfg.name = "Pane Wrapper";
        cfg.protocol = "Mock";

        TerminalPane pane(cfg);
        QVERIFY(pane.component() != nullptr);
        QCOMPARE(pane.terminalWidget(), pane.component()->terminalWidget());
        QCOMPARE(pane.backend(), pane.component()->backend());
        QCOMPARE(pane.logger(), pane.component()->logger());
    }
};

QTEST_MAIN(TestTerminalComponent)
#include "test_terminal_component.moc"
