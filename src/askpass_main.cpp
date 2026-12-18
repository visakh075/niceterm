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

    bool isExplicitTwoFactor = prompt.contains("one-time", Qt::CaseInsensitive) ||
                               prompt.contains("onetime", Qt::CaseInsensitive) ||
                               prompt.contains("otp", Qt::CaseInsensitive) ||
                               prompt.contains("totp", Qt::CaseInsensitive) ||
                               prompt.contains("2fa", Qt::CaseInsensitive) ||
                               prompt.contains("two-factor", Qt::CaseInsensitive) ||
                               prompt.contains("two factor", Qt::CaseInsensitive) ||
                               prompt.contains("verification", Qt::CaseInsensitive) ||
                               prompt.contains("authenticator", Qt::CaseInsensitive) ||
                               prompt.contains("passcode", Qt::CaseInsensitive) ||
                               prompt.contains("duo", Qt::CaseInsensitive);

    bool hasPasswordKeyword = !isExplicitTwoFactor &&
                              (prompt.contains("password", Qt::CaseInsensitive) ||
                               prompt.contains("passphrase", Qt::CaseInsensitive));

    bool isTwoFactor = isExplicitTwoFactor ||
                       (!hasPasswordKeyword &&
                        (prompt.contains("code", Qt::CaseInsensitive) ||
                         prompt.contains("token", Qt::CaseInsensitive) ||
                         prompt.contains("challenge", Qt::CaseInsensitive)));

    QString secret = qEnvironmentVariable("NICETERM_TOTP_SECRET");
    QString savedPassword = qEnvironmentVariable("NICETERM_SSH_PASSWORD");
    QString savedKeyPassphrase = qEnvironmentVariable("NICETERM_KEY_PASSPHRASE");

    // If secret or password is not provided in env, look up in ConfigManager
    if (secret.isEmpty() || savedPassword.isEmpty()) {
        auto& cfgMgr = NiceTerm::ConfigManager::instance();
        QString sessCfg = qEnvironmentVariable("NICETERM_SESSION_CONFIG");
        if (sessCfg.isEmpty()) {
            sessCfg = NiceTerm::AppConfig::instance().sessionConfigPath;
        }
        QString filePass = qEnvironmentVariable("NICETERM_FILE_PASSPHRASE");
        cfgMgr.load(sessCfg, filePass);
        QString sId = qEnvironmentVariable("NICETERM_SESSION_ID");
        QString host = qEnvironmentVariable("NICETERM_SSH_HOST");
        QString user = qEnvironmentVariable("NICETERM_SSH_USER");

        if (!sId.isEmpty() && cfgMgr.hasSession(sId)) {
            auto s = cfgMgr.getSession(sId);
            if (secret.isEmpty()) secret = s.totpSecret;
            if (savedPassword.isEmpty()) savedPassword = s.password;
        } else if (!host.isEmpty()) {
            for (const auto& s : cfgMgr.sessions()) {
                if (s.host == host && (user.isEmpty() || s.username == user)) {
                    if (secret.isEmpty() && !s.totpSecret.isEmpty()) secret = s.totpSecret;
                    if (savedPassword.isEmpty() && !s.password.isEmpty()) savedPassword = s.password;
                    break;
                }
            }
        }
    }

    // 1. If 2FA prompt and secret is available, output code directly (unless explicitly disabled with NICETERM_AUTO_2FA=0)
    bool auto2FaDisabled = (qEnvironmentVariable("NICETERM_AUTO_2FA") == "0");
    if (isTwoFactor && !auto2FaDisabled && !secret.isEmpty()) {
        QString code = NiceTerm::TotpGenerator::generateTotp(secret);
        if (!code.isEmpty()) {
            std::cout << code.toStdString() << std::endl;
            return 0;
        }
    }

    // 2. If key passphrase prompt and saved key passphrase exists, output directly
    if (!savedKeyPassphrase.isEmpty() && prompt.contains("passphrase", Qt::CaseInsensitive)) {
        std::cout << savedKeyPassphrase.toStdString() << std::endl;
        return 0;
    }

    // 3. If password prompt and saved password exists, output directly
    if (!savedPassword.isEmpty() && (!isTwoFactor || hasPasswordKeyword)) {
        std::cout << savedPassword.toStdString() << std::endl;
        return 0;
    }

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    if (!qEnvironmentVariableIsSet("DISPLAY") && !qEnvironmentVariableIsSet("WAYLAND_DISPLAY")) {
        std::cerr << "niceterm-askpass: No graphical display available ($DISPLAY and $WAYLAND_DISPLAY are unset)." << std::endl;
        return 1;
    }
#endif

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
            QString filePass = qEnvironmentVariable("NICETERM_FILE_PASSPHRASE");
        cfgMgr.load(sessCfg, filePass);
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
