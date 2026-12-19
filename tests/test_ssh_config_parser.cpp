#include <QApplication>
#include <QTest>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QDir>
#include "../src/backend/SshConfigParser.h"
#include "../src/ui/SessionDialog.h"
#include "../src/ui/SshConfigImportDialog.h"

using namespace NiceTerm;

class TestSshConfigParser : public QObject {
    Q_OBJECT
private slots:
    void testParseDirectHost() {
        QString sample = R"(
# Sample SSH Config
Host webserver
    HostName 192.168.1.100
    User devops
    Port 2200
    IdentityFile ~/.ssh/id_rsa
)";
        auto entries = SshConfigParser::parseString(sample);
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries[0].hostPattern, QString("webserver"));
        QCOMPARE(entries[0].hostName, QString("192.168.1.100"));
        QCOMPARE(entries[0].user, QString("devops"));
        QCOMPARE(entries[0].port, 2200);
        QVERIFY(entries[0].identityFile.endsWith("/.ssh/id_rsa"));
    }

    void testParseProxyCommandAndJump() {
        QString sample = R"(
Host bastion
    HostName bastion.example.com
    User jumpuser
    Port 22

Host internal-db
    HostName 10.0.0.15
    User postgres
    ProxyCommand ssh -W %h:%p bastion
    ForwardAgent yes
    Compression yes

Host internal-api
    HostName 10.0.0.20
    User apiuser
    ProxyJump bastion.example.com:22
    LocalForward 8080 localhost:80
    DynamicForward 1080
)";
        auto entries = SshConfigParser::parseString(sample);
        QCOMPARE(entries.size(), 3);

        // Entry 1: internal-db
        QCOMPARE(entries[1].hostPattern, QString("internal-db"));
        QCOMPARE(entries[1].proxyCommand, QString("ssh -W %h:%p bastion"));
        QVERIFY(entries[1].forwardAgent);
        QVERIFY(entries[1].compression);

        SessionConfig cfgDb = SshConfigParser::entryToSessionConfig(entries[1]);
        QCOMPARE(cfgDb.proxyType, QString("ProxyCommand"));
        QCOMPARE(cfgDb.proxyCommand, QString("ssh -W %h:%p bastion"));
        QVERIFY(cfgDb.forwardAgent);
        QVERIFY(cfgDb.compression);

        // Entry 2: internal-api
        QCOMPARE(entries[2].hostPattern, QString("internal-api"));
        QCOMPARE(entries[2].proxyJump, QString("bastion.example.com:22"));
        QCOMPARE(entries[2].localForward, QString("8080:localhost:80"));
        QCOMPARE(entries[2].dynamicForward, QString("1080"));

        SessionConfig cfgApi = SshConfigParser::entryToSessionConfig(entries[2]);
        QCOMPARE(cfgApi.proxyType, QString("ProxyJump"));
        QCOMPARE(cfgApi.proxyJump, QString("bastion.example.com:22"));
        QCOMPARE(cfgApi.localForward, QString("8080:localhost:80"));
        QCOMPARE(cfgApi.dynamicForward, QString("1080"));
    }

    void testParseCustomOptions() {
        QString sample = R"(
Host secure-box
    HostName secure.corp.net
    StrictHostKeyChecking accept-new
    ServerAliveInterval 30
    Ciphers chacha20-poly1305@openssh.com
)";
        auto entries = SshConfigParser::parseString(sample);
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries[0].serverAliveInterval, 30);
        QVERIFY(entries[0].customOptions.contains("StrictHostKeyChecking=accept-new"));
        QVERIFY(entries[0].customOptions.contains("Ciphers=chacha20-poly1305@openssh.com"));
    }

    void testUserDelldebConfiguration() {
        QString sample = R"(
Host delldeb_*
    User hermit
    IdentityFile /home/hermit/.ssh/delldeb/hpdeb_delldeb
    DynamicForward 8507
    LocalForward 8096 localhost:8096
    LocalForward 9000 localhost:9000
    LocalForward 8081 localhost:81
    LocalForward 8022 localhost:22

Host delldeb_d
    HostName 192.169.0.108
    Port 22

Host delldeb_l
    HostName 10.106.48.162
    Port 503

Host delldeb_cloud
    HostName delldeb.visakh075.com
    ProxyCommand cloudflared access ssh --hostname %h
)";
        auto entries = SshConfigParser::parseString(sample);
        // Should produce 3 concrete hosts with inherited properties
        QCOMPARE(entries.size(), 3);

        // Host 1: delldeb_d
        QCOMPARE(entries[0].hostPattern, QString("delldeb_d"));
        QCOMPARE(entries[0].hostName, QString("192.169.0.108"));
        QCOMPARE(entries[0].user, QString("hermit"));
        QCOMPARE(entries[0].port, 22);
        QCOMPARE(entries[0].identityFile, QString("/home/hermit/.ssh/delldeb/hpdeb_delldeb"));
        QCOMPARE(entries[0].dynamicForward, QString("8507"));
        QCOMPARE(entries[0].localForwards.size(), 4);
        QVERIFY(entries[0].localForwards.contains("8096:localhost:8096"));
        QVERIFY(entries[0].localForwards.contains("9000:localhost:9000"));
        QVERIFY(entries[0].localForwards.contains("8081:localhost:81"));
        QVERIFY(entries[0].localForwards.contains("8022:localhost:22"));

        // Host 2: delldeb_l
        QCOMPARE(entries[1].hostPattern, QString("delldeb_l"));
        QCOMPARE(entries[1].hostName, QString("10.106.48.162"));
        QCOMPARE(entries[1].port, 503);
        QCOMPARE(entries[1].user, QString("hermit"));
        QCOMPARE(entries[1].identityFile, QString("/home/hermit/.ssh/delldeb/hpdeb_delldeb"));

        // Host 3: delldeb_cloud
        QCOMPARE(entries[2].hostPattern, QString("delldeb_cloud"));
        QCOMPARE(entries[2].hostName, QString("delldeb.visakh075.com"));
        QCOMPARE(entries[2].user, QString("hermit"));
        QCOMPARE(entries[2].proxyCommand, QString("cloudflared access ssh --hostname %h"));

        // Test conversion to SessionConfig
        SessionConfig cfgCloud = SshConfigParser::entryToSessionConfig(entries[2]);
        QCOMPARE(cfgCloud.proxyType, QString("ProxyCommand"));
        QCOMPARE(cfgCloud.proxyCommand, QString("cloudflared access ssh --hostname %h"));
        QCOMPARE(cfgCloud.username, QString("hermit"));
        QCOMPARE(cfgCloud.dynamicForward, QString("8507"));
        QCOMPARE(cfgCloud.localForwards.size(), 4);
    }

    void testSessionDialogFieldPopulation() {
        SessionConfig cfg;
        cfg.name = "prod-db-server";
        cfg.host = "10.0.50.15";
        cfg.port = 2222;
        cfg.username = "dbadmin";
        cfg.authType = "key";
        cfg.keyPath = "/home/hermit/.ssh/id_rsa";
        cfg.proxyType = "ProxyCommand";
        cfg.proxyCommand = "ssh -W %h:%p bastion.prod.net";
        cfg.forwardAgent = true;
        cfg.compression = true;
        cfg.localForward = "5432 localhost:5432";
        cfg.dynamicForward = "1080";
        cfg.initialCommand = "tmux new -A -s dev";
        cfg.extraOptions = QStringList{"StrictHostKeyChecking=accept-new"};

        SessionDialog dlg(cfg);
        dlg.populateFromConfig(cfg);

        SessionConfig result = dlg.sessionConfig();
        QCOMPARE(result.name, QString("prod-db-server"));
        QCOMPARE(result.host, QString("10.0.50.15"));
        QCOMPARE(result.port, 2222);
        QCOMPARE(result.username, QString("dbadmin"));
        QCOMPARE(result.authType, QString("key"));
        QCOMPARE(result.keyPath, QString("/home/hermit/.ssh/id_rsa"));
        QCOMPARE(result.proxyType, QString("ProxyCommand"));
        QCOMPARE(result.proxyCommand, QString("ssh -W %h:%p bastion.prod.net"));
        QVERIFY(result.forwardAgent);
        QVERIFY(result.compression);
        QCOMPARE(result.localForward, QString("5432 localhost:5432"));
        QCOMPARE(result.dynamicForward, QString("1080"));
        QCOMPARE(result.initialCommand, QString("tmux new -A -s dev"));
        QVERIFY(result.extraOptions.contains("StrictHostKeyChecking=accept-new"));
    }

    void testSshConfigImportDialog() {
        QTemporaryFile tempFile;
        QVERIFY(tempFile.open());
        QString sample = R"(
Host server1
    HostName 192.168.1.10
    User user1

Host server2
    HostName 192.168.1.20
    User user2
    Port 2222
    RemoteCommand /bin/zsh
)";
        tempFile.write(sample.toUtf8());
        tempFile.close();

        SshConfigImportDialog dlg(tempFile.fileName());
        QCOMPARE(dlg.targetFolder(), QString("SSH Config"));
        QVERIFY(dlg.updateExisting());

        auto sessions = dlg.selectedSessions();
        QCOMPARE(sessions.size(), 2);
        QCOMPARE(sessions[0].name, QString("server1"));
        QCOMPARE(sessions[0].host, QString("192.168.1.10"));
        QCOMPARE(sessions[0].username, QString("user1"));
        QCOMPARE(sessions[1].name, QString("server2"));
        QCOMPARE(sessions[1].port, 2222);
        QCOMPARE(sessions[1].initialCommand, QString("/bin/zsh"));
    }

    void testParseForwardListAndNormalization() {
        QString input = "8096 localhost:8096, 9000 localhost:9000, 8081 localhost:81, 8022 localhost:22";
        auto list = SshConfigParser::parseForwardList(input);
        QCOMPARE(list.size(), 4);
        QCOMPARE(list[0], QString("8096:localhost:8096"));
        QCOMPARE(list[1], QString("9000:localhost:9000"));
        QCOMPARE(list[2], QString("8081:localhost:81"));
        QCOMPARE(list[3], QString("8022:localhost:22"));

        // Test with mixed colons and newlines
        QString multiline = "127.0.0.1:8096 10.0.0.5:8096\n9000:localhost:9000\n8081 localhost:81";
        auto list2 = SshConfigParser::parseForwardList(multiline);
        QCOMPARE(list2.size(), 3);
        QCOMPARE(list2[0], QString("127.0.0.1:8096:10.0.0.5:8096"));
        QCOMPARE(list2[1], QString("9000:localhost:9000"));
        QCOMPARE(list2[2], QString("8081:localhost:81"));
    }

    void testIncludeExpansionAndSshG() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        QVERIFY(QDir(tempDir.path()).mkpath("conf.d"));

        // Create a dummy key file so identityFile existence check passes
        QString keyPath = tempDir.filePath("shared_key");
        {
            QFile kf(keyPath);
            QVERIFY(kf.open(QIODevice::WriteOnly));
            kf.write("DUMMY");
        }

        // Write included server file
        {
            QFile f1(tempDir.filePath("conf.d/app.conf"));
            QVERIFY(f1.open(QIODevice::WriteOnly));
            f1.write("Host app-prod\n    HostName 10.20.30.40\n    Port 2222\n");
        }

        // Write main config with Include + common Host * defaults
        QString mainCfg = tempDir.filePath("config");
        {
            QFile f0(mainCfg);
            QVERIFY(f0.open(QIODevice::WriteOnly));
            f0.write(QString("Include conf.d/*.conf\n\nHost *\n    User shared-user\n    IdentityFile %1\n    ServerAliveInterval 45\n")
                         .arg(keyPath).toUtf8());
        }

        auto entries = SshConfigParser::parseFile(mainCfg);
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries[0].hostPattern, QString("app-prod"));
        QCOMPARE(entries[0].hostName, QString("10.20.30.40"));
        QCOMPARE(entries[0].port, 2222);
        QCOMPARE(entries[0].user, QString("shared-user"));
        QCOMPARE(entries[0].identityFile, keyPath);
        QCOMPARE(entries[0].serverAliveInterval, 45);

        // Also test parseSshGOutput directly
        QString sampleSshG = QString(
            "hostname 10.20.30.40\n"
            "user deploy\n"
            "port 2202\n"
            "identityfile /nonexistent/default_key\n"
            "identityfile %1\n"
            "proxyjump bastion.internal\n"
            "forwardagent yes\n"
            "compression yes\n"
            "serveraliveinterval 30\n"
            "localforward 8080 127.0.0.1:80\n").arg(keyPath);
        SshConfigEntry parsed = SshConfigParser::parseSshGOutput("web1", sampleSshG);
        QCOMPARE(parsed.hostPattern, QString("web1"));
        QCOMPARE(parsed.hostName, QString("10.20.30.40"));
        QCOMPARE(parsed.user, QString("deploy"));
        QCOMPARE(parsed.port, 2202);
        QCOMPARE(parsed.identityFile, keyPath);
        QCOMPARE(parsed.proxyJump, QString("bastion.internal"));
        QVERIFY(parsed.forwardAgent);
        QVERIFY(parsed.compression);
        QCOMPARE(parsed.serverAliveInterval, 30);
        QCOMPARE(parsed.localForward, QString("8080:127.0.0.1:80"));
    }
};

QTEST_MAIN(TestSshConfigParser)
#include "test_ssh_config_parser.moc"

