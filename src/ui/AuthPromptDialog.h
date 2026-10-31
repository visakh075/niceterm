#ifndef NICETERM_AUTHPROMPTDIALOG_H
#define NICETERM_AUTHPROMPTDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QTimer>
#include "../core/SessionConfig.h"

namespace NiceTerm {

class AuthPromptDialog : public QDialog {
    Q_OBJECT
public:
    explicit AuthPromptDialog(const QString& prompt, bool isTwoFactor, const SessionConfig& config, QWidget* parent = nullptr);

    QString enteredCode() const;
    bool rememberPassword() const;

private slots:
    void onUseTotpClicked();
    void updateCountdown();

private:
    void setupUi();

    QString m_prompt;
    bool m_isTwoFactor = false;
    SessionConfig m_config;

    QLineEdit* m_codeEdit = nullptr;
    QCheckBox* m_rememberCheck = nullptr;
    QPushButton* m_totpBtn = nullptr;
    QLabel* m_countdownLabel = nullptr;
    QTimer* m_timer = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_AUTHPROMPTDIALOG_H

