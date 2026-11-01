#include <QApplication>
#include <QStyleFactory>
#include <iostream>
#include "core/TotpGenerator.h"
#include "core/SessionConfig.h"
#include "core/ConfigManager.h"
#include "core/AppConfig.h"
#include "ui/AuthPromptDialog.h"
#include "ui/Theme.h"
#include "ui/IconHelper.h"

int main(int argc, char* argv[]) {
    QString prompt = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : "Verification code:";

    bool isTwoFactor = prompt.contains("code", Qt::CaseInsensitive) ||
                       prompt.contains("otp", Qt::CaseInsensitive) ||
                       prompt.contains("passcode", Qt::CaseInsensitive) ||
                       prompt.contains("verification", Qt::CaseInsensitive);

    QString secret = qEnvironmentVariable("NICETERM_TOTP_SECRET");
    bool autoSubmit2Fa = (qEnvironmentVariable("NICETERM_AUTO_2FA") == "1");

    // 1. If 2FA prompt and auto-submit is enabled, output code directly
    if (isTwoFactor && autoSubmit2Fa && !secret.isEmpty()) {
        QString code = NiceTerm::TotpGenerator::generateTotp(secret);
        if (!code.isEmpty()) {
            std::cout << code.toStdString() << std::endl;
            return 0;
        }
    }

    // 2. If password prompt and saved password exists, output directly
    QString savedPassword = qEnvironmentVariable("NICETERM_SSH_PASSWORD");
    if (!isTwoFactor && !savedPassword.isEmpty()) {
        std::cout << savedPassword.toStdString() << std::endl;
        return 0;
    }

    // 3. Launch GUI dialog in NiceTerm
    QApplication app(argc, argv);
    app.setOrganizationName("NiceTerm");
    app.setApplicationName("NiceTerm");
    app.setWindowIcon(NiceTerm::IconHelper::appIcon());

    NiceTerm::AppConfig::instance().load();
    QString themeName = qEnvironmentVariable("NICETERM_THEME");
    if (themeName.isEmpty()) {
        themeName = NiceTerm::AppConfig::instance().theme;
    }
    if (!themeName.isEmpty()) {
        if (themeName.endsWith(".json", Qt::CaseInsensitive)) {
            NiceTerm::Theme::loadTheme(themeName);
        } else {
            NiceTerm::Theme::applyPreset(themeName);
        }
    }

    app.setStyle(QStyleFactory::create("Fusion"));
    app.setStyleSheet(NiceTerm::Theme::getDarkStyleSheet());
    app.setFont(NiceTerm::Theme::defaultGuiFont());

    NiceTerm::SessionConfig config;
    config.id = qEnvironmentVariable("NICETERM_SESSION_ID");
    config.username = qEnvironmentVariable("NICETERM_SSH_USER");
    config.host = qEnvironmentVariable("NICETERM_SSH_HOST");
    config.totpSecret = secret;

    NiceTerm::AuthPromptDialog dlg(prompt, isTwoFactor, config);
    if (dlg.exec() == QDialog::Accepted) {
        QString entered = dlg.enteredCode();
        if (!isTwoFactor && dlg.rememberPassword() && !entered.isEmpty()) {
            // Save entered password back to session config
            auto& cfgMgr = NiceTerm::ConfigManager::instance();
            QString sessCfg = qEnvironmentVariable("NICETERM_SESSION_CONFIG");
            if (sessCfg.isEmpty()) {
                sessCfg = NiceTerm::AppConfig::instance().sessionConfigPath;
            }
            cfgMgr.load(sessCfg);
            QString sId = config.id;
            bool updated = false;
            if (!sId.isEmpty() && cfgMgr.hasSession(sId)) {
                auto s = cfgMgr.getSession(sId);
                s.password = entered;
                s.authType = "password";
                cfgMgr.updateSession(s);
                updated = true;
            } else {
                for (auto s : cfgMgr.sessions()) {
                    if (s.host == config.host && (config.username.isEmpty() || s.username == config.username)) {
                        s.password = entered;
                        s.authType = "password";
                        cfgMgr.updateSession(s);
                        updated = true;
                        break;
                    }
                }
            }
            if (updated) {
                cfgMgr.save();
            }
        }
        std::cout << entered.toStdString() << std::endl;
        return 0;
    }

    return 1;
}
