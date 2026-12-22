#include "AuthPromptDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/TotpGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialogButtonBox>

namespace NiceTerm {

AuthPromptDialog::AuthPromptDialog(const QString& prompt, bool isTwoFactor, const SessionConfig& config, QWidget* parent)
    : QDialog(parent), m_prompt(prompt), m_isTwoFactor(isTwoFactor), m_config(config)
{
    setWindowTitle(m_isTwoFactor ? "Two-Factor Authentication (2FA)" : "SSH Authentication Required");
    setModal(true);
    setMinimumWidth(420);
    setupUi();

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &AuthPromptDialog::updateCountdown);
    m_timer->start();
    updateCountdown();
}

void AuthPromptDialog::setupUi() {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    // Title / Header
    auto headerLayout = new QHBoxLayout();
    auto iconLabel = new QLabel(this);
    iconLabel->setPixmap(m_isTwoFactor ? IconHelper::logActiveIcon().pixmap(24, 24) : IconHelper::sshIcon().pixmap(24, 24));
    headerLayout->addWidget(iconLabel);

    auto titleLayout = new QVBoxLayout();
    auto titleLabel = new QLabel(m_isTwoFactor ? "Verification Code Required" : "Password / Passphrase Required", this);
    titleLabel->setStyleSheet(Theme::authDialogTitleStyle());
    auto hostLabel = new QLabel(QString("Target: %1@%2:%3").arg(m_config.username.isEmpty() ? "user" : m_config.username).arg(m_config.host).arg(m_config.port), this);
    hostLabel->setStyleSheet(Theme::authDialogHostStyle());
    titleLayout->addWidget(titleLabel);
    titleLayout->addWidget(hostLabel);

    headerLayout->addLayout(titleLayout);
    headerLayout->addStretch();
    layout->addLayout(headerLayout);

    // Prompt Label
    auto promptLabel = new QLabel(m_prompt.isEmpty() ? "Please enter your authentication code:" : m_prompt, this);
    promptLabel->setStyleSheet(Theme::authDialogPromptStyle());
    layout->addWidget(promptLabel);

    // Code Input Field
    m_codeEdit = new QLineEdit(this);
    m_codeEdit->setPlaceholderText(m_isTwoFactor ? "Enter 6-digit code (e.g. 123456)" : "Enter password / passphrase");
    m_codeEdit->setStyleSheet(Theme::authDialogCodeEditStyle());
    if (!m_isTwoFactor) {
        m_codeEdit->setEchoMode(QLineEdit::Password);
        m_rememberCheck = new QCheckBox("Remember password for this session", this);
        m_rememberCheck->setChecked(true);
    }
    layout->addWidget(m_codeEdit);
    if (m_rememberCheck) {
        layout->addWidget(m_rememberCheck);
    }

    // Optional Quick Fill button from TOTP Secret
    if (!m_config.totpSecret.isEmpty() && m_isTwoFactor) {
        auto totpLayout = new QHBoxLayout();
        m_totpBtn = new QPushButton(IconHelper::lockIcon(QColor("#ffffff")), "Fill with Generated Code", this);
        m_totpBtn->setStyleSheet(Theme::authDialogTotpButtonStyle());
        connect(m_totpBtn, &QPushButton::clicked, this, &AuthPromptDialog::onUseTotpClicked);
        totpLayout->addWidget(m_totpBtn);

        m_countdownLabel = new QLabel(this);
        m_countdownLabel->setStyleSheet(Theme::authDialogHostStyle());
        totpLayout->addWidget(m_countdownLabel);
        totpLayout->addStretch();

        layout->addLayout(totpLayout);
    }

    // Dialog Button Box
    auto btnBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto okBtn = btnBox->button(QDialogButtonBox::Ok)) {
        okBtn->setText("Submit");
        okBtn->setIcon(IconHelper::checkIcon(QColor("#ffffff")));
        okBtn->setStyleSheet(Theme::authDialogOkButtonStyle());
    }
    if (auto cancelBtn = btnBox->button(QDialogButtonBox::Cancel)) {
        cancelBtn->setIcon(IconHelper::closeIcon());
    }
    connect(btnBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(btnBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_codeEdit, &QLineEdit::returnPressed, this, &QDialog::accept);
    layout->addWidget(btnBox);

    // Pre-fill generated code if TOTP secret is present
    if (!m_config.totpSecret.isEmpty() && m_isTwoFactor) {
        QString liveCode = TotpGenerator::generateTotp(m_config.totpSecret);
        if (!liveCode.isEmpty()) {
            m_codeEdit->setText(liveCode);
            m_codeEdit->selectAll();
        }
    }

    m_codeEdit->setFocus();
    raise();
    activateWindow();
}

QString AuthPromptDialog::enteredCode() const {
    return m_codeEdit->text().trimmed();
}

bool AuthPromptDialog::rememberPassword() const {
    return m_rememberCheck ? m_rememberCheck->isChecked() : false;
}

void AuthPromptDialog::onUseTotpClicked() {
    QString code = TotpGenerator::generateTotp(m_config.totpSecret);
    if (!code.isEmpty()) {
        m_codeEdit->setText(code);
        accept();
    }
}

void AuthPromptDialog::updateCountdown() {
    if (!m_config.totpSecret.isEmpty() && m_isTwoFactor) {
        int remaining = TotpGenerator::secondsRemaining();
        QString code = TotpGenerator::generateTotp(m_config.totpSecret);
        if (m_totpBtn) {
            m_totpBtn->setText(QString("Use 2FA Code: %1").arg(code));
        }
        if (m_countdownLabel) {
            m_countdownLabel->setText(QString("(refreshes in %1s)").arg(remaining));
        }
    }
}

} // namespace NiceTerm

