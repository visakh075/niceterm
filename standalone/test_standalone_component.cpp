#include "crypto_totp.hpp"
#include "json_min.hpp"
#include "session_store.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

using namespace niceterm_cli;

int main() {
    // 1. TOTP RFC 6238 test vectors
    const std::string rfcSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";
    assert(generateTotp(rfcSecret, 59) == "287082");
    assert(generateTotp(rfcSecret, 1111111109) == "081804");
    assert(generateTotp(rfcSecret, 1234567890) == "005924");

    // 2. JSON & SessionConfig parsing
    const std::string sampleJson = R"({
        "sessions": [
            {
                "id": "ssh-1",
                "name": "Prod Bastion",
                "folder": "Production",
                "protocol": "SSH",
                "host": "bastion.example.com",
                "port": 2222,
                "username": "ops",
                "authType": "key",
                "keyPath": "/home/ops/.ssh/id_ed25519",
                "totpSecret": "JBSWY3DPEHPK3PXP",
                "autoLog": true
            },
            {
                "id": "uart-1",
                "name": "Board UART",
                "protocol": "Serial",
                "portName": "/dev/ttyUSB0",
                "baudRate": 115200
            }
        ]
    })";

    const std::string tmpSessions = "/tmp/niceterm_cli_test_sessions.json";
    {
        std::ofstream f(tmpSessions);
        f << sampleJson;
    }

    std::vector<SessionConfig> sessions;
    assert(loadSavedSessions(tmpSessions, "", sessions));
    assert(sessions.size() == 2);
    assert(sessions[0].name == "Prod Bastion");
    assert(sessions[0].port == 2222);
    assert(sessions[0].keyPath == "/home/ops/.ssh/id_ed25519");
    assert(sessions[0].totpSecret == "JBSWY3DPEHPK3PXP");
    assert(sessions[0].autoLog == true);
    assert(sessions[1].protocol == "Serial");
    assert(sessions[1].portName == "/dev/ttyUSB0");
    assert(sessions[1].baudRate == 115200);
    std::remove(tmpSessions.c_str());

    // 3. SessionLogger Plain ANSI stripping + pause/resume
    const std::string tmpLog = "/tmp/niceterm_cli_test.log";
    std::remove(tmpLog.c_str());
    SessionLogger logger;
    assert(logger.start(tmpLog, LogMode::Plain, false));
    const std::string line1 = "\x1b(B\x1b[32mZero-Qt OK\x1b[0m\x1b(B\n";
    logger.log(line1.data(), line1.size());
    logger.pause();
    const std::string line2 = "Paused\n";
    logger.log(line2.data(), line2.size());
    logger.resume();
    const std::string line3 = "Resumed\n";
    logger.log(line3.data(), line3.size());
    logger.stop();

    std::string logged = readFileString(tmpLog);
    assert(logged.find("Zero-Qt OK") != std::string::npos);
    assert(logged.find("\x1b[32m") == std::string::npos);
    assert(logged.find("Paused") == std::string::npos);
    assert(logged.find("Resumed") != std::string::npos);
    std::remove(tmpLog.c_str());

    // 4. Timestamped mode + partial-line flush + NiceTerm %n/%D/%h/%s pattern
    const std::string tmpTsLog = "/tmp/niceterm_cli_ts_test.log";
    std::remove(tmpTsLog.c_str());
    assert(logger.start(tmpTsLog, LogMode::Timestamped, false));
    const std::string tsLine1 = "First line\nPartial";
    logger.log(tsLine1.data(), tsLine1.size());
    logger.stop();

    std::string tsLogged = readFileString(tmpTsLog);
    assert(tsLogged.find("] First line\n") != std::string::npos);
    assert(tsLogged.find("] Partial") != std::string::npos);
    std::remove(tmpTsLog.c_str());

    std::string fname = SessionLogger::generateFilename("%Y%M%D_%h%m%s_%n.log", "Prod Host", "10.0.0.1");
    assert(fname.find("Prod_Host.log") != std::string::npos);
    assert(fname.find('%') == std::string::npos);

    // 5. Save + Encrypt (AES-256-GCM formatVersion 3) + Load round-trip
    const std::string tmpEncSessions = "/tmp/niceterm_cli_enc_sessions.json";
    std::remove(tmpEncSessions.c_str());
    SessionConfig s1;
    s1.id = generateUuid();
    s1.name = "Encrypted SSH";
    s1.protocol = "SSH";
    s1.host = "10.20.30.40";
    s1.port = 2222;
    s1.username = "root";
    s1.totpSecret = "JBSWY3DPEHPK3PXP";
    s1.autoLog = true;

    std::vector<SessionConfig> toSave = {s1};
    assert(saveSavedSessions(tmpEncSessions, "my-vault-pass", toSave, true));
    assert(isSessionsFileEncrypted(tmpEncSessions));

    std::vector<SessionConfig> wrongPass;
    assert(!loadSavedSessions(tmpEncSessions, "wrong-pass", wrongPass));

    std::vector<SessionConfig> decrypted;
    assert(loadSavedSessions(tmpEncSessions, "my-vault-pass", decrypted));
    assert(decrypted.size() == 1);
    assert(decrypted[0].id == s1.id);
    assert(decrypted[0].name == "Encrypted SSH");
    assert(decrypted[0].host == "10.20.30.40");
    assert(decrypted[0].port == 2222);
    assert(decrypted[0].totpSecret == "JBSWY3DPEHPK3PXP");
    assert(decrypted[0].autoLog == true);
    std::remove(tmpEncSessions.c_str());

    // 4. Test scrypt vault secret encryption, EmbeddedKeyConfig preservation, and 0600 materialization
    const std::string vaultPass = "StandaloneVaultPass!2026";
    const std::string samplePem = "-----BEGIN OPENSSH PRIVATE KEY-----\nSTANDALONE_KEY\n-----END OPENSSH PRIVATE KEY-----";
    std::string encKey = encryptVaultSecret(samplePem, vaultPass);
    assert(encKey.rfind("enc:scrypt:", 0) == 0);
    std::string decKey;
    assert(decryptVaultSecret(encKey, vaultPass, decKey));
    assert(decKey == samplePem);
    assert(!decryptVaultSecret(encKey, "WrongPass", decKey));

    EmbeddedKeyConfig ek;
    ek.id = "vault-key-1";
    ek.name = "Portable Ed25519";
    ek.keyType = "OpenSSH";
    ek.encryptedPrivateKey = encKey;
    ek.keyPassphrase = "key-unlock-pass";

    std::string tmpKeyPath;
    assert(materializeEmbeddedKey(ek, vaultPass, tmpKeyPath));
    struct stat kst {};
    assert(stat(tmpKeyPath.c_str(), &kst) == 0);
    assert((kst.st_mode & 0777) == 0600);
    cleanupSecureTempFile(tmpKeyPath);
    assert(stat(tmpKeyPath.c_str(), &kst) != 0);

    // Verify embeddedKeyId & cached keys/workspaces preservation across save/load
    SessionConfig vaultSess;
    vaultSess.id = "sess-vault-1";
    vaultSess.name = "Vault Host";
    vaultSess.protocol = "SSH";
    vaultSess.host = "vault.example.com";
    vaultSess.embeddedKeyId = ek.id;
    const std::string tmpVaultFile = "/tmp/niceterm_cli_vault_bundle.json";
    SessionBundleExtras extras;
    extras.keys.push_back(ek);
    sessionBundleCache()[tmpVaultFile] = extras;
    assert(saveSavedSessions(tmpVaultFile, vaultPass, {vaultSess}, true));

    std::vector<SessionConfig> loadedVaultSessions;
    assert(loadSavedSessions(tmpVaultFile, vaultPass, loadedVaultSessions));
    assert(loadedVaultSessions.size() == 1);
    assert(loadedVaultSessions[0].embeddedKeyId == ek.id);
    assert(getCachedVaultKeys(tmpVaultFile).size() == 1);
    std::remove(tmpVaultFile.c_str());

    // 7. CLI Application Log write / read / clear
    const std::string tmpAppLog = "/tmp/niceterm_cli_app_log_test.log";
    std::remove(tmpAppLog.c_str());
    appLogInfo("Test info entry", tmpAppLog);
    appLogWarn("Test warn entry", tmpAppLog);
    auto logLines = readAppLogLines(100, tmpAppLog);
    assert(logLines.size() == 2);
    assert(logLines[0].find("[INFO] Test info entry") != std::string::npos);
    assert(logLines[1].find("[WARN] Test warn entry") != std::string::npos);
    assert(clearAppLog(tmpAppLog));
    assert(readAppLogLines(100, tmpAppLog).empty());
    std::remove(tmpAppLog.c_str());

    // 8. 2FA TOTP generation validation (RFC 6238 SHA1 test vector at t=59)
    // "12345678901234567890" in Base32 is GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ -> 8 digits 94287082 -> 6 digits 287082
    assert(generateTotp("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", 59) == "287082");
    assert(generateTotp("!!!").empty());

    // 9. SSH Config import: wildcard templates, forwards, Include, and upsert preserving 2FA/vault keys
    const std::string sshIncFile = "/tmp/niceterm_cli_ssh_inc.conf";
    const std::string sshMainFile = "/tmp/niceterm_cli_ssh_main.conf";
    {
        std::ofstream incOut(sshIncFile);
        incOut << "Host prod_*\n"
               << "  User ops\n"
               << "  ForwardAgent yes\n"
               << "  LocalForward 8080 localhost:80\n"
               << "\n"
               << "Host prod_web\n"
               << "  HostName 10.20.30.40\n"
               << "  Port 2222\n"
               << "  ProxyJump bastion\n"
               << "  DynamicForward 1080\n"
               << "  Compression yes\n"
               << "  RemoteCommand tmux new -A -s main\n";
    }
    {
        std::ofstream mainOut(sshMainFile);
        mainOut << "Include " << sshIncFile << "\n";
    }
    auto importedSsh = parseSshConfigFile(sshMainFile, "SSH Config", false);
    assert(importedSsh.size() == 1);
    assert(importedSsh[0].name == "prod_web");
    assert(importedSsh[0].host == "10.20.30.40");
    assert(importedSsh[0].username == "ops");
    assert(importedSsh[0].port == 2222);
    assert(importedSsh[0].proxyType == "ProxyJump");
    assert(importedSsh[0].proxyJump == "bastion");
    assert(importedSsh[0].forwardAgent);
    assert(importedSsh[0].compression);
    assert(importedSsh[0].dynamicForward == "1080");
    assert(importedSsh[0].initialCommand == "tmux new -A -s main");
    assert(importedSsh[0].localForwards.size() == 1 && importedSsh[0].localForwards[0] == "8080:localhost:80");
    assert(importedSsh[0].customConfigFile == sshMainFile);

    std::vector<SessionConfig> existingList;
    SessionConfig prev = importedSsh[0];
    prev.id = "keep-id-1";
    prev.totpSecret = "JBSWY3DPEHPK3PXP";
    prev.embeddedKeyId = "vault-key-1";
    existingList.push_back(prev);
    importedSsh[0].port = 2223;
    assert(upsertImportedSessions(existingList, importedSsh, true) == 1);
    assert(existingList.size() == 1);
    assert(existingList[0].id == "keep-id-1");
    assert(existingList[0].port == 2223);
    assert(existingList[0].totpSecret == "JBSWY3DPEHPK3PXP");
    assert(existingList[0].embeddedKeyId == "vault-key-1");
    std::remove(sshIncFile.c_str());
    std::remove(sshMainFile.c_str());

    // 7. Portable path discovery
    {
        const std::string portableDir = "/tmp/niceterm_cli_portable_test";
        ensureParentDir(portableDir + "/app_config.json");
        {
            std::ofstream cfgOut(portableDir + "/app_config.json");
            cfgOut << "{\"sessionConfigPath\": \"usb_sessions.json\"}\n";
        }
        setenv("NICETERM_PORTABLE_DIR", portableDir.c_str(), 1);
        assert(portableDataDir() == portableDir);
        assert(defaultNiceTermAppConfigPath() == portableDir + "/app_config.json");
        assert(defaultNiceTermSessionsPath() == portableDir + "/usb_sessions.json");
        unsetenv("NICETERM_PORTABLE_DIR");
        std::remove((portableDir + "/app_config.json").c_str());
        rmdir(portableDir.c_str());
    }

    std::cout << "All zero-Qt standalone tests passed.\n";
    return 0;
}
