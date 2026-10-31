#include "TerminalPane.h"
#include "IconHelper.h"
#include "AuthPromptDialog.h"
#include "Theme.h"
#include "../core/TotpGenerator.h"
#include "../core/ConfigManager.h"
#include "../backend/SshBackend.h"
#include "../backend/MockBackend.h"
#include "../backend/SerialBackend.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>
#include <QStyleOption>
#include <QPainter>

namespace NiceTerm {

TerminalPane::TerminalPane(const SessionConfig& config, QWidget* parent)
    : QWidget(parent), m_config(config)
{
    m_terminalWidget = new TerminalWidget(this);
    m_terminalWidget->applyConfig(m_config);

    m_logger = new SessionLogger(this);
    connect(m_logger, &SessionLogger::loggingStarted, this, &TerminalPane::onLoggingStarted);
    connect(m_logger, &SessionLogger::loggingStopped, this, &TerminalPane::onLoggingStopped);

    if (m_config.protocol == "Mock") {
        m_backend = new MockBackend(this);
    } else if (m_config.protocol == "Serial") {
        m_backend = new SerialBackend(this);
    } else {
        m_backend = new SshBackend(this);
    }

    connect(m_backend, &ITerminalBackend::dataReceived, this, &TerminalPane::onBackendDataReceived);
    connect(m_backend, &ITerminalBackend::authPromptDetected, this, &TerminalPane::onAuthPromptDetected);
    connect(m_backend, &ITerminalBackend::connected, this, &TerminalPane::onBackendConnected);
    connect(m_backend, &ITerminalBackend::disconnected, this, &TerminalPane::onBackendDisconnected);
    connect(m_backend, &ITerminalBackend::errorOccurred, this, &TerminalPane::onBackendError);

    connect(m_terminalWidget, &TerminalWidget::sendData, this, &TerminalPane::onTerminalSendData);
    connect(m_terminalWidget, &TerminalWidget::terminalResized, this, &TerminalPane::onTerminalResized);
    connect(m_terminalWidget, &TerminalWidget::titleChanged, this, &TerminalPane::titleChanged);

    setupUi();
    setActivePane(false);
}

TerminalPane::~TerminalPane() {
    if (m_logger->isLogging()) {
        m_logger->stopLogging();
    }
    if (m_backend->isConnected()) {
        m_backend->disconnectSession();
    }
}

void TerminalPane::setupUi() {
    setObjectName("terminalPane");
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(1, 1, 1, 1);
    mainLayout->setSpacing(0);

    // Modern compact header (26px height)
    m_headerWidget = new QWidget(this);
    m_headerWidget->setFixedHeight(26);
    m_headerWidget->setObjectName("paneHeader");
    m_headerWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_headerWidget->setAutoFillBackground(true);

    auto headerLayout = new QHBoxLayout(m_headerWidget);
    headerLayout->setContentsMargins(6, 0, 4, 0);
    headerLayout->setSpacing(6);

    // Protocol Icon
    m_iconLabel = new QLabel(m_headerWidget);
    m_iconLabel->setObjectName("paneIcon");
    m_iconLabel->setAttribute(Qt::WA_TranslucentBackground, true);
    m_iconLabel->setAutoFillBackground(false);
    if (m_config.protocol == "SSH") {
        m_iconLabel->setPixmap(IconHelper::sshIcon().pixmap(14, 14));
    } else if (m_config.protocol == "Serial") {
        m_iconLabel->setPixmap(IconHelper::serialIcon().pixmap(14, 14));
    } else {
        m_iconLabel->setPixmap(IconHelper::mockIcon().pixmap(14, 14));
    }
    headerLayout->addWidget(m_iconLabel);

    // Title
    m_titleLabel = new QLabel(m_config.name, m_headerWidget);
    m_titleLabel->setObjectName("paneTitle");
    m_titleLabel->setAttribute(Qt::WA_TranslucentBackground, true);
    m_titleLabel->setAutoFillBackground(false);
    headerLayout->addWidget(m_titleLabel);

    // Status Dot
    m_statusDot = new QLabel(m_headerWidget);
    m_statusDot->setObjectName("paneStatusDot");
    m_statusDot->setAttribute(Qt::WA_TranslucentBackground, true);
    m_statusDot->setAutoFillBackground(false);
    m_statusDot->setFixedSize(8, 8);
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connecting));
    m_statusDot->setToolTip("Connecting...");
    headerLayout->addWidget(m_statusDot);

    // Log Badge
    m_logBadge = new QLabel(m_headerWidget);
    m_logBadge->setObjectName("paneLogBadge");
    m_logBadge->setAttribute(Qt::WA_TranslucentBackground, true);
    m_logBadge->setAutoFillBackground(false);
    m_logBadge->setStyleSheet(Theme::paneLogBadgeStyle());
    m_logBadge->setVisible(false);
    headerLayout->addWidget(m_logBadge);

    // Live 2FA / TOTP Button (if configured)
    if (!m_config.totpSecret.isEmpty()) {
        m_totpBtn = new QToolButton(m_headerWidget);
        m_totpBtn->setFocusPolicy(Qt::NoFocus);
        m_totpBtn->setIcon(IconHelper::sshIcon());
        m_totpBtn->setStyleSheet(Theme::paneTotpButtonStyle());
        m_totpBtn->setToolTip("Click to send live 2FA verification code to session");
        connect(m_totpBtn, &QToolButton::clicked, this, [this]() {
            QString code = TotpGenerator::generateTotp(m_config.totpSecret);
            if (!code.isEmpty()) {
                m_backend->writeData(code.toUtf8() + "\r");
            }
        });
        headerLayout->addWidget(m_totpBtn);

        m_totpTimer = new QTimer(this);
        m_totpTimer->setInterval(1000);
        connect(m_totpTimer, &QTimer::timeout, this, &TerminalPane::updateTotpHeader);
        m_totpTimer->start();
        updateTotpHeader();
    }

    headerLayout->addStretch();

    // Helper for sleek icon buttons
    auto makeIconButton = [this, headerLayout](const QIcon& icon, const QString& tooltip) -> QToolButton* {
        auto btn = new QToolButton(m_headerWidget);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIcon(icon);
        btn->setIconSize(QSize(14, 14));
        btn->setFixedSize(22, 22);
        btn->setAutoRaise(true);
        btn->setToolTip(tooltip);
        btn->setStyleSheet(Theme::headerIconButtonStyle());
        headerLayout->addWidget(btn);
        return btn;
    };

    // Duplicate Pane Icon Button
    m_duplicateBtn = makeIconButton(IconHelper::duplicateIcon(QColor(190, 190, 190)), "Duplicate Pane (Ctrl+Shift+D)");
    connect(m_duplicateBtn, &QToolButton::clicked, this, [this]() {
        emit duplicateRequested(this);
    });

    // Split Vertical (Side-by-side)
    m_splitVBtn = makeIconButton(IconHelper::splitVerticalIcon(QColor(190, 190, 190)), "Split Vertically (Ctrl+Shift+E)");
    connect(m_splitVBtn, &QToolButton::clicked, this, [this]() {
        emit splitRequested(this, Qt::Horizontal);
    });

    // Split Horizontal (Top/bottom)
    m_splitHBtn = makeIconButton(IconHelper::splitHorizontalIcon(QColor(190, 190, 190)), "Split Horizontally (Ctrl+Shift+O)");
    connect(m_splitHBtn, &QToolButton::clicked, this, [this]() {
        emit splitRequested(this, Qt::Vertical);
    });

    // Session Log Toggle
    m_logBtn = makeIconButton(IconHelper::logIcon(QColor(190, 190, 190)), "Toggle Session Logging");
    connect(m_logBtn, &QToolButton::clicked, this, &TerminalPane::toggleLogging);

    // Close Button with distinct red-hover style
    m_closeBtn = new QToolButton(m_headerWidget);
    m_closeBtn->setObjectName("paneCloseButton");
    m_closeBtn->setFocusPolicy(Qt::NoFocus);
    m_closeBtn->setIcon(IconHelper::closeIcon(QColor(190, 190, 190)));
    m_closeBtn->setIconSize(QSize(12, 12));
    m_closeBtn->setFixedSize(22, 22);
    m_closeBtn->setAutoRaise(true);
    m_closeBtn->setCursor(Qt::PointingHandCursor);
    m_closeBtn->setToolTip("Close Pane (Ctrl+Shift+W)");
    m_closeBtn->setStyleSheet(Theme::paneCloseButtonStyle());
    connect(m_closeBtn, &QToolButton::clicked, this, [this]() {
        emit closeRequested(this);
    });
    headerLayout->addWidget(m_closeBtn);

    mainLayout->addWidget(m_headerWidget);
    mainLayout->addWidget(m_terminalWidget, 1);
}

void TerminalPane::setActivePane(bool active) {
    m_isActive = active;
    m_headerWidget->setStyleSheet(Theme::paneHeaderStyle(active));
    setStyleSheet(Theme::paneBorderStyle(active));
    if (active) {
        m_terminalWidget->setFocus();
    }
}

QSize TerminalPane::sizeHint() const {
    if (m_terminalWidget) {
        QSize termHint = m_terminalWidget->sizeHint();
        return QSize(termHint.width(), termHint.height() + 26);
    }
    return QSize(640, 426);
}

QSize TerminalPane::minimumSizeHint() const {
    if (m_terminalWidget) {
        QSize termMin = m_terminalWidget->minimumSizeHint();
        return QSize(termMin.width(), termMin.height() + 26);
    }
    return QSize(100, 80);
}

void TerminalPane::paintEvent(QPaintEvent* event) {
    QStyleOption opt;
    opt.initFrom(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
    QWidget::paintEvent(event);
}

void TerminalPane::mousePressEvent(QMouseEvent* event) {
    QWidget::mousePressEvent(event);
    emit paneFocused(this);
}

void TerminalPane::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu(this);
    menu.addAction(IconHelper::duplicateIcon(), "Duplicate Pane", this, [this]() {
        emit duplicateRequested(this);
    });
    menu.addAction(IconHelper::splitVerticalIcon(), "Split Vertically", this, [this]() {
        emit splitRequested(this, Qt::Horizontal);
    });
    menu.addAction(IconHelper::splitHorizontalIcon(), "Split Horizontally", this, [this]() {
        emit splitRequested(this, Qt::Vertical);
    });
    menu.addSeparator();
    menu.addAction(m_logger->isLogging() ? IconHelper::logActiveIcon() : IconHelper::logIcon(),
                   m_logger->isLogging() ? "Stop Logging" : "Start Logging...", this, &TerminalPane::toggleLogging);
    menu.addSeparator();
    menu.addAction("Clear Screen", m_terminalWidget, &TerminalWidget::clearScreen);
    menu.addAction(IconHelper::closeIcon(), "Close Pane", this, [this]() {
        emit closeRequested(this);
    });
    menu.exec(event->globalPos());
}

void TerminalPane::connectSession() {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connecting));
    m_statusDot->setToolTip("Connecting...");
    m_backend->connectSession(m_config);
}

void TerminalPane::disconnectSession() {
    m_backend->disconnectSession();
}

void TerminalPane::onBackendDataReceived(const QByteArray& data) {
    m_terminalWidget->appendData(data);
    if (m_logger->isLogging()) {
        m_logger->logData(data);
    }
}

void TerminalPane::onTerminalSendData(const QByteArray& data) {
    m_backend->writeData(data);
}

void TerminalPane::onTerminalResized(int rows, int cols) {
    m_backend->resizePty(rows, cols);
}

void TerminalPane::onBackendConnected() {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connected));
    m_statusDot->setToolTip("Connected");

    if (m_config.autoLog && !m_logger->isLogging()) {
        QString dir = m_config.logDirectory.isEmpty() ? QDir::homePath() : m_config.logDirectory;
        QString fname = SessionLogger::generateLogFilename(m_config.logFileNamePattern, m_config.name, m_config.host);
        QString fullPath = dir + "/" + fname;
        LogMode mode = (m_config.logMode == "Raw") ? LogMode::Raw :
                       (m_config.logMode == "Timestamped") ? LogMode::Timestamped : LogMode::Plain;
        m_logger->startLogging(fullPath, mode, m_config.logAppend);
    }
}

void TerminalPane::onBackendDisconnected(const QString& reason) {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Disconnected));
    m_statusDot->setToolTip(QString("Disconnected: %1").arg(reason));
}

void TerminalPane::onBackendError(const QString& error) {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Disconnected));
    m_statusDot->setToolTip(QString("Error: %1").arg(error));
}

void TerminalPane::toggleLogging() {
    if (m_logger->isLogging()) {
        m_logger->stopLogging();
    } else {
        startLoggingWithDialog();
    }
}

void TerminalPane::startLoggingWithDialog() {
    QString dir = m_config.logDirectory.isEmpty() ? QDir::homePath() : m_config.logDirectory;
    QString defaultName = SessionLogger::generateLogFilename(m_config.logFileNamePattern, m_config.name, m_config.host);
    QString fullDefault = dir + "/" + defaultName;

    QString chosen = QFileDialog::getSaveFileName(this, "Select Session Log File", fullDefault,
                                                 "Log Files (*.log *.txt);;All Files (*)");
    if (!chosen.isEmpty()) {
        LogMode mode = (m_config.logMode == "Raw") ? LogMode::Raw :
                       (m_config.logMode == "Timestamped") ? LogMode::Timestamped : LogMode::Plain;
        m_logger->startLogging(chosen, mode, true);
    }
}

void TerminalPane::onLoggingStarted(const QString& filePath) {
    QFileInfo fi(filePath);
    m_logBadge->setText(QString("● REC"));
    m_logBadge->setToolTip(filePath);
    m_logBadge->setVisible(true);
    m_logBtn->setIcon(IconHelper::logActiveIcon());
}

void TerminalPane::onLoggingStopped() {
    m_logBadge->setVisible(false);
    m_logBtn->setIcon(IconHelper::logIcon(QColor(190, 190, 190)));
}

void TerminalPane::onAuthPromptDetected(const QString& prompt, bool isTwoFactor) {
    if (isTwoFactor) {
        if (m_config.autoSubmit2Fa && !m_config.totpSecret.isEmpty()) {
            QString code = TotpGenerator::generateTotp(m_config.totpSecret);
            if (!code.isEmpty()) {
                m_backend->writeData(code.toUtf8() + "\r");
                return;
            }
        }

        if (m_config.showGui2FaPrompt) {
            AuthPromptDialog dlg(prompt, true, m_config, this);
            if (dlg.exec() == QDialog::Accepted) {
                QString code = dlg.enteredCode();
                if (!code.isEmpty()) {
                    m_backend->writeData(code.toUtf8() + "\r");
                }
            }
            return;
        }
    } else {
        // Password / Passphrase prompt
        if (!m_config.password.isEmpty()) {
            m_backend->writeData(m_config.password.toUtf8() + "\r");
            return;
        }

        if (m_config.showGui2FaPrompt) {
            AuthPromptDialog dlg(prompt, false, m_config, this);
            if (dlg.exec() == QDialog::Accepted) {
                QString secret = dlg.enteredCode();
                if (!secret.isEmpty()) {
                    if (dlg.rememberPassword()) {
                        m_config.password = secret;
                        m_config.authType = "password";
                        ConfigManager::instance().load();
                        if (ConfigManager::instance().hasSession(m_config.id)) {
                            ConfigManager::instance().updateSession(m_config);
                            ConfigManager::instance().save();
                        }
                    }
                    m_backend->writeData(secret.toUtf8() + "\r");
                }
            }
        }
    }
}

void TerminalPane::updateTotpHeader() {
    if (m_totpBtn && !m_config.totpSecret.isEmpty()) {
        QString code = TotpGenerator::generateTotp(m_config.totpSecret);
        int remaining = TotpGenerator::secondsRemaining();
        m_totpBtn->setText(QString("2FA: %1 (%2s)").arg(code).arg(remaining));
    }
}

} // namespace NiceTerm
