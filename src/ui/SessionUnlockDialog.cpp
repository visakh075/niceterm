#include "SessionUnlockDialog.h"
#include "Theme.h"
#include "IconHelper.h"
#include "../core/CryptoHelper.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>

namespace NiceTerm {

SessionUnlockDialog::SessionUnlockDialog(const QString& filePath, QWidget* parent)
    : QDialog(parent), m_filePath(filePath)
{
    setWindowTitle("Unlock Session File");
    setWindowIcon(IconHelper::lockIcon());
    setModal(true);
    setMinimumWidth(520);
    setupUi();
}

void SessionUnlockDialog::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(14);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    // Header with lock icon and title
    auto headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(12);

    auto iconLabel = new QLabel(this);
    iconLabel->setPixmap(IconHelper::lockIcon(Theme::defaultIconColorAccent()).pixmap(32, 32));
    headerLayout->addWidget(iconLabel, 0, Qt::AlignVCenter);

    auto headerTextLayout = new QVBoxLayout();
    headerTextLayout->setSpacing(2);
    auto titleLabel = new QLabel("Session Configuration File Locked", this);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 2);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);

    auto descLabel = new QLabel("Enter your passphrase to unlock and load your saved sessions.", this);
    descLabel->setWordWrap(true);
    descLabel->setStyleSheet(Theme::statusBarMutedStyle());

    headerTextLayout->addWidget(titleLabel);
    headerTextLayout->addWidget(descLabel);
    headerLayout->addLayout(headerTextLayout, 1);
    mainLayout->addLayout(headerLayout);

    // Full path display
    auto pathLabel = new QLabel(m_filePath, this);
    pathLabel->setStyleSheet(QString("font-family: monospace; font-size: 11px; padding: 6px 10px; background: %1; border: 1px solid %2; border-radius: 4px; color: %3;")
        .arg(Theme::colors().bgSurface)
        .arg(Theme::colors().borderDefault)
        .arg(Theme::colors().textMuted));
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(pathLabel);

    // Password input row
    auto passLayout = new QHBoxLayout();
    passLayout->setSpacing(8);
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText("Enter file passphrase");
    connect(m_passwordEdit, &QLineEdit::returnPressed, this, &SessionUnlockDialog::onUnlockClicked);

    m_showPassBtn = new QPushButton(IconHelper::eyeIcon(), "Show", this);
    m_showPassBtn->setMinimumWidth(82);
    connect(m_showPassBtn, &QPushButton::clicked, this, &SessionUnlockDialog::toggleShowPassword);

    passLayout->addWidget(m_passwordEdit, 1);
    passLayout->addWidget(m_showPassBtn);
    mainLayout->addLayout(passLayout);

    // Error label
    m_errorLabel = new QLabel(this);
    m_errorLabel->setStyleSheet("color: #ef4444; font-weight: bold; font-size: 11px;");
    m_errorLabel->hide();
    mainLayout->addWidget(m_errorLabel);

    // Unified bottom action bar (file actions on left, Cancel/Unlock on right)
    auto btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(8);

    auto openAnotherBtn = new QPushButton(IconHelper::folderOpenIcon(), "Open Another...", this);
    connect(openAnotherBtn, &QPushButton::clicked, this, &SessionUnlockDialog::onOpenAnotherClicked);

    auto createNewBtn = new QPushButton(IconHelper::plusIcon(), "Create New...", this);
    connect(createNewBtn, &QPushButton::clicked, this, &SessionUnlockDialog::onCreateNewClicked);

    btnLayout->addWidget(openAnotherBtn);
    btnLayout->addWidget(createNewBtn);
    btnLayout->addStretch(1);

    auto cancelBtn = new QPushButton(IconHelper::closeIcon(), "Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, [this]() {
        m_action = Cancelled;
        reject();
    });

    auto unlockBtn = new QPushButton(IconHelper::lockIcon(QColor("#ffffff")), "Unlock", this);
    unlockBtn->setObjectName("primaryButton");
    unlockBtn->setDefault(true);
    connect(unlockBtn, &QPushButton::clicked, this, &SessionUnlockDialog::onUnlockClicked);

    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(unlockBtn);
    mainLayout->addLayout(btnLayout);

    m_passwordEdit->setFocus();
}

void SessionUnlockDialog::toggleShowPassword() {
    if (m_passwordEdit->echoMode() == QLineEdit::Password) {
        m_passwordEdit->setEchoMode(QLineEdit::Normal);
        m_showPassBtn->setText("Hide");
    } else {
        m_passwordEdit->setEchoMode(QLineEdit::Password);
        m_showPassBtn->setText("Show");
    }
}

void SessionUnlockDialog::onUnlockClicked() {
    QString pass = m_passwordEdit->text();
    if (pass.isEmpty()) {
        m_errorLabel->setText("Please enter the passphrase.");
        m_errorLabel->show();
        return;
    }

    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_errorLabel->setText("Unable to open file for reading.");
        m_errorLabel->show();
        return;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        m_errorLabel->setText("Corrupted JSON format in session file.");
        m_errorLabel->show();
        return;
    }

    EncryptedPayload payload = EncryptedPayload::fromJson(doc.object());
    bool ok = false;
    QByteArray plain = CryptoHelper::decryptPayload(payload, pass, &ok);
    if (!ok || plain.isEmpty()) {
        m_errorLabel->setText("Incorrect passphrase. Please try again.");
        m_errorLabel->show();
        m_passwordEdit->selectAll();
        m_passwordEdit->setFocus();
        return;
    }

    m_passphrase = pass;
    m_action = Unlocked;
    accept();
}

void SessionUnlockDialog::onOpenAnotherClicked() {
    m_action = OpenAnother;
    reject();
}

void SessionUnlockDialog::onCreateNewClicked() {
    m_action = CreateNew;
    reject();
}

} // namespace NiceTerm
