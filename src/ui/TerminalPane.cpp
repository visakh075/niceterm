#include "TerminalPane.h"
#include "MainWindow.h"
#include "IconHelper.h"
#include "AuthPromptDialog.h"
#include "SftpBrowserDialog.h"
#include "Theme.h"
#include "../core/TotpGenerator.h"
#include "../core/ConfigManager.h"
#include "../core/AppConfig.h"
#include "../backend/SshBackend.h"
#include "../backend/MockBackend.h"
#include "../backend/SerialBackend.h"
#include "../backend/LocalBackend.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>
#include <QStyleOption>
#include <QPainter>
#include <QDrag>
#include <QMimeData>
#include <QUrl>
#include <QApplication>
#include <QDataStream>

namespace NiceTerm {

TerminalPane::TerminalPane(const SessionConfig& config, QWidget* parent)
    : QWidget(parent), m_config(config)
{
    m_terminalWidget = new TerminalWidget(this);
    m_terminalWidget->applyConfig(m_config);
    m_terminalWidget->setAcceptDrops(true);
    m_terminalWidget->installEventFilter(this);

    m_logger = new SessionLogger(this);
    connect(m_logger, &SessionLogger::loggingStarted, this, &TerminalPane::onLoggingStarted);
    connect(m_logger, &SessionLogger::loggingStopped, this, &TerminalPane::onLoggingStopped);

    if (m_config.protocol == "Mock") {
        m_backend = new MockBackend(this);
    } else if (m_config.protocol == "Serial") {
        m_backend = new SerialBackend(this);
    } else if (m_config.protocol == "Local") {
        m_backend = new LocalBackend(this);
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
    connect(m_terminalWidget, &TerminalWidget::textCopied, this, &TerminalPane::textCopied);

    connect(&AppConfig::instance(), &AppConfig::configChanged, this, [this]() {
        if (m_terminalWidget) {
            m_terminalWidget->applyConfig(m_config);
        }
    });

    connect(&ConfigManager::instance(), &ConfigManager::sessionUpdated, this, [this](const SessionConfig& updated) {
        if (!m_config.id.isEmpty() && m_config.id == updated.id) {
            m_config = updated;
            if (m_titleLabel) {
                m_titleLabel->setText(m_config.name);
            }
        }
    });

    setMinimumSize(120, 80);
    setupUi();
    setActivePane(false);
}

TerminalPane::~TerminalPane() {
    disconnect();
    if (m_logger) {
        m_logger->disconnect(this);
        if (m_logger->isLogging()) {
            m_logger->stopLogging();
        }
    }
    if (m_backend && m_backend->isConnected()) {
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
    m_headerWidget->installEventFilter(this);

    auto headerLayout = new QHBoxLayout(m_headerWidget);
    headerLayout->setContentsMargins(8, 0, 4, 0);
    headerLayout->setSpacing(6);

    // Title
    m_titleLabel = new QLabel(m_config.name, m_headerWidget);
    m_titleLabel->setObjectName("paneTitle");
    m_titleLabel->setAttribute(Qt::WA_TranslucentBackground, true);
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_titleLabel->setAutoFillBackground(false);
    m_titleLabel->setStyleSheet(Theme::paneTitleStyle(false));
    headerLayout->addWidget(m_titleLabel);

    // Status Dot
    m_statusDot = new QLabel(m_headerWidget);
    m_statusDot->setObjectName("paneStatusDot");
    m_statusDot->setAttribute(Qt::WA_TranslucentBackground, true);
    m_statusDot->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_statusDot->setAutoFillBackground(false);
    m_statusDot->setFixedSize(8, 8);
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connecting));
    m_statusDot->setToolTip("Connecting...");
    headerLayout->addWidget(m_statusDot);

    // Log Badge
    m_logBadge = new QLabel(m_headerWidget);
    m_logBadge->setObjectName("paneLogBadge");
    m_logBadge->setAttribute(Qt::WA_TranslucentBackground, true);
    m_logBadge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_logBadge->setAutoFillBackground(false);
    m_logBadge->setStyleSheet(Theme::paneLogBadgeStyle());
    m_logBadge->setVisible(false);
    headerLayout->addWidget(m_logBadge);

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

    // Reconnect Button (visible when disconnected or in error state)
    m_reconnectBtn = makeIconButton(IconHelper::refreshIcon(Theme::defaultIconColorAccent()), "Reconnect Session");
    m_reconnectBtn->setObjectName("paneReconnectButton");
    m_reconnectBtn->setCursor(Qt::PointingHandCursor);
    m_reconnectBtn->setStyleSheet(Theme::paneReconnectButtonStyle());
    m_reconnectBtn->setVisible(false);
    connect(m_reconnectBtn, &QToolButton::clicked, this, &TerminalPane::reconnect);

    // SFTP File Browser Button (for SSH and SFTP sessions)
    bool isSshOrSftp = (m_config.protocol == "SSH" || m_config.protocol == "SFTP" || !m_config.host.isEmpty());
    if (isSshOrSftp) {
        m_sftpBtn = makeIconButton(IconHelper::sftpIcon(), "Open SFTP File Browser");
        connect(m_sftpBtn, &QToolButton::clicked, this, &TerminalPane::openSftpBrowser);
    }

    // Duplicate Pane Icon Button
    m_duplicateBtn = makeIconButton(IconHelper::duplicateIcon(), "Duplicate Pane (Ctrl+Shift+D)");
    connect(m_duplicateBtn, &QToolButton::clicked, this, [this]() {
        emit duplicateRequested(this);
    });

    // Split Vertical (Side-by-side)
    m_splitVBtn = makeIconButton(IconHelper::splitVerticalIcon(), "Split Vertically (Ctrl+Shift+E)");
    connect(m_splitVBtn, &QToolButton::clicked, this, [this]() {
        emit splitRequested(this, Qt::Horizontal);
    });

    // Split Horizontal (Top/bottom)
    m_splitHBtn = makeIconButton(IconHelper::splitHorizontalIcon(), "Split Horizontally (Ctrl+Shift+O)");
    connect(m_splitHBtn, &QToolButton::clicked, this, [this]() {
        emit splitRequested(this, Qt::Vertical);
    });

    // Session Log Toggle
    m_logBtn = makeIconButton(IconHelper::logIcon(), "Toggle Session Logging");
    connect(m_logBtn, &QToolButton::clicked, this, &TerminalPane::toggleLogging);

    // Close Button with distinct red-hover style
    m_closeBtn = new QToolButton(m_headerWidget);
    m_closeBtn->setObjectName("paneCloseButton");
    m_closeBtn->setFocusPolicy(Qt::NoFocus);
    m_closeBtn->setIcon(IconHelper::closeIcon());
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
    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(Theme::paneTitleStyle(active));
    }
    if (active) {
        m_terminalWidget->setFocus();
    }
}

void TerminalPane::applyTheme() {
    m_headerWidget->setStyleSheet(Theme::paneHeaderStyle(m_isActive));
    setStyleSheet(Theme::paneBorderStyle(m_isActive));
    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(Theme::paneTitleStyle(m_isActive));
    }
    if (m_reconnectBtn) {
        m_reconnectBtn->setIcon(IconHelper::refreshIcon(Theme::defaultIconColorAccent()));
        m_reconnectBtn->setStyleSheet(Theme::paneReconnectButtonStyle());
    }
    if (m_sftpBtn) {
        m_sftpBtn->setIcon(IconHelper::sftpIcon());
        m_sftpBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_duplicateBtn) {
        m_duplicateBtn->setIcon(IconHelper::duplicateIcon());
        m_duplicateBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_splitVBtn) {
        m_splitVBtn->setIcon(IconHelper::splitVerticalIcon());
        m_splitVBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_splitHBtn) {
        m_splitHBtn->setIcon(IconHelper::splitHorizontalIcon());
        m_splitHBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_logBtn) {
        m_logBtn->setIcon(m_logger && m_logger->isLogging() ? IconHelper::logActiveIcon() : IconHelper::logIcon());
        m_logBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_closeBtn) {
        m_closeBtn->setIcon(IconHelper::closeIcon());
        m_closeBtn->setStyleSheet(Theme::paneCloseButtonStyle());
    }
    if (m_statusDot) {
        StatusState st = StatusState::Disconnected;
        if (m_backend) {
            st = m_backend->isConnected() ? StatusState::Connected : StatusState::Disconnected;
        }
        m_statusDot->setStyleSheet(Theme::statusDotStyle(st));
    }
    if (m_logBadge) {
        m_logBadge->setStyleSheet(Theme::paneLogBadgeStyle());
    }
    if (m_terminalWidget) {
        m_terminalWidget->applyTheme();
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

bool TerminalPane::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_headerWidget) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragStartPos = me->pos();
                emit paneFocused(this);
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto me = static_cast<QMouseEvent*>(event);
            if ((me->buttons() & Qt::LeftButton) && !m_dragStartPos.isNull()) {
                if ((me->pos() - m_dragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
                    auto drag = new QDrag(this);
                    auto mime = new QMimeData;
                    QByteArray data;
                    QDataStream ds(&data, QIODevice::WriteOnly);
                    ds << reinterpret_cast<quintptr>(this);
                    mime->setData("application/x-niceterm-pane", data);
                    drag->setMimeData(mime);

                    QPixmap pixmap(140, 24);
                    pixmap.fill(Qt::transparent);
                    QPainter p(&pixmap);
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setBrush(QColor(Theme::colors().bgHeaderActive));
                    p.setPen(QColor(Theme::colors().borderFocus));
                    p.drawRoundedRect(pixmap.rect().adjusted(1, 1, -1, -1), 4, 4);
                    p.setPen(QColor(Theme::colors().textPrimary));
                    p.drawText(pixmap.rect().adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, m_config.name);

                    drag->setPixmap(pixmap);
                    drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
                    m_dragStartPos = QPoint();
                    drag->exec(Qt::MoveAction);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_dragStartPos = QPoint();
        }
    } else if (watched == m_terminalWidget) {
        if (event->type() == QEvent::DragEnter) {
            auto de = static_cast<QDragEnterEvent*>(event);
            if ((m_config.protocol == "SSH" || m_config.protocol == "SFTP" || !m_config.host.isEmpty()) && de->mimeData()->hasUrls()) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::DragMove) {
            auto de = static_cast<QDragMoveEvent*>(event);
            if ((m_config.protocol == "SSH" || m_config.protocol == "SFTP" || !m_config.host.isEmpty()) && de->mimeData()->hasUrls()) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto de = static_cast<QDropEvent*>(event);
            if (de->mimeData()->hasUrls()) {
                QStringList localFiles;
                for (const QUrl& url : de->mimeData()->urls()) {
                    if (url.isLocalFile()) {
                        localFiles.append(url.toLocalFile());
                    }
                }
                if (!localFiles.isEmpty()) {
                    de->acceptProposedAction();
                    auto btn = QMessageBox::question(this, "SFTP File Upload",
                        QString("Upload %1 dropped file(s) to remote server (%2) via SFTP?")
                        .arg(localFiles.size()).arg(m_config.host),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                    if (btn == QMessageBox::Yes) {
                        auto mainWin = qobject_cast<MainWindow*>(window());
                        if (mainWin) {
                            auto dock = mainWin->openSftpSession(m_config);
                            if (dock && dock->browserWidget()) {
                                dock->browserWidget()->onFilesDropped(localFiles);
                            }
                        } else {
                            auto dialog = new SftpBrowserDialog(m_config, this);
                            dialog->show();
                            dialog->onFilesDropped(localFiles);
                        }
                    }
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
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

void TerminalPane::openSftpBrowser() {
    auto mainWin = qobject_cast<MainWindow*>(window());
    if (mainWin) {
        mainWin->openSftpSession(m_config);
    } else {
        auto dialog = new SftpBrowserDialog(m_config, this);
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    }
}

void TerminalPane::populatePaneMenu(QMenu* menu) {
    if (!menu) return;

    if (m_backend && !m_backend->isConnected()) {
        menu->addAction(IconHelper::refreshIcon(Theme::defaultIconColorAccent()), "Reconnect Session", this, &TerminalPane::reconnect);
        menu->addSeparator();
    }
    if (m_config.protocol == "SSH" || m_config.protocol == "SFTP" || !m_config.host.isEmpty()) {
        menu->addAction(IconHelper::sftpIcon(), "Open SFTP File Browser...", this, &TerminalPane::openSftpBrowser);
        menu->addSeparator();
    }
    menu->addAction(IconHelper::duplicateIcon(), "Duplicate Pane (Ctrl+Shift+D)", this, [this]() {
        emit duplicateRequested(this);
    });
    menu->addAction(IconHelper::splitVerticalIcon(), "Split Vertically (Ctrl+Shift+E)", this, [this]() {
        emit splitRequested(this, Qt::Horizontal);
    });
    menu->addAction(IconHelper::splitHorizontalIcon(), "Split Horizontally (Ctrl+Shift+O)", this, [this]() {
        emit splitRequested(this, Qt::Vertical);
    });
    menu->addAction(IconHelper::newTabIcon(), "Detach to New Tab", this, [this]() {
        emit detachRequested(this);
    });
    menu->addSeparator();
    menu->addAction(m_logger && m_logger->isLogging() ? IconHelper::logActiveIcon() : IconHelper::logIcon(),
                    m_logger && m_logger->isLogging() ? "Stop Logging" : "Start Logging...", this, &TerminalPane::toggleLogging);
    menu->addSeparator();
    menu->addAction("Clear Screen", m_terminalWidget, &TerminalWidget::clearScreen);
    menu->addAction("Clear Scrollback", m_terminalWidget, &TerminalWidget::clearScrollback);
    menu->addAction(IconHelper::closeIcon(), "Close Pane (Ctrl+Shift+W)", this, [this]() {
        emit closeRequested(this);
    });
}

void TerminalPane::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu(this);
    populatePaneMenu(&menu);
    menu.exec(event->globalPos());
}

void TerminalPane::connectSession() {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connecting));
    m_statusDot->setToolTip("Connecting...");
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(false);
    }
    if (m_terminalWidget && m_backend) {
        int r = m_terminalWidget->terminalRows();
        int c = m_terminalWidget->terminalCols();
        if (r > 0 && c > 0) {
            m_backend->resizePty(r, c);
        }
    }
    m_backend->connectSession(m_config);
}

void TerminalPane::disconnectSession() {
    if (m_backend) {
        m_backend->disconnectSession();
    }
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(true);
    }
}

void TerminalPane::reconnect() {
    connectSession();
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
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(false);
    }

    bool autoLog = AppConfig::instance().resolveAutoLog(m_config.autoLog);
    if (autoLog && !m_logger->isLogging("individual")) {
        QString dir = AppConfig::instance().resolveLogDirectory(m_config.logDirectory);
        QString pattern = AppConfig::instance().resolveLogFileNamePattern(m_config.logFileNamePattern);
        QString target = (m_config.protocol == "Serial") ? (m_config.portName.isEmpty() ? "serial" : m_config.portName) :
                         (m_config.protocol == "Local") ? "localhost" : m_config.host;
        QString fname = SessionLogger::generateLogFilename(pattern, m_config.name, target);
        QString fullPath = dir + "/" + fname;
        QString modeStr = AppConfig::instance().resolveLogMode(m_config.logMode);
        LogMode mode = (modeStr == "Raw") ? LogMode::Raw :
                       (modeStr == "Timestamped") ? LogMode::Timestamped : LogMode::Plain;
        bool append = AppConfig::instance().resolveLogAppend(m_config.logAppend);
        m_logger->startLogging(fullPath, mode, append, "individual");
        updateLogBadge();
    }
}

void TerminalPane::onBackendDisconnected(const QString& reason) {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Disconnected));
    m_statusDot->setToolTip(QString("Disconnected: %1").arg(reason));
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(true);
    }
}

void TerminalPane::onBackendError(const QString& error) {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Disconnected));
    m_statusDot->setToolTip(QString("Error: %1").arg(error));
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(true);
    }
}

void TerminalPane::toggleLogging() {
    if (isIndividualLogging()) {
        m_logger->stopLogging("individual");
        updateLogBadge();
    } else {
        startLoggingWithDialog();
    }
}

void TerminalPane::startLoggingWithDialog() {
    QString dir = AppConfig::instance().resolveLogDirectory(m_config.logDirectory);
    QString pattern = AppConfig::instance().resolveLogFileNamePattern(m_config.logFileNamePattern);
    QString target = (m_config.protocol == "Serial") ? (m_config.portName.isEmpty() ? "serial" : m_config.portName) :
                     (m_config.protocol == "Local") ? "localhost" : m_config.host;
    QString defaultName = SessionLogger::generateLogFilename(pattern, m_config.name, target);
    QString fullDefault = dir + "/" + defaultName;

    QString chosen = QFileDialog::getSaveFileName(this, "Select Session Log File", fullDefault,
                                                 "Log Files (*.log *.txt);;All Files (*)");
    if (!chosen.isEmpty()) {
        QString modeStr = AppConfig::instance().resolveLogMode(m_config.logMode);
        LogMode mode = (modeStr == "Raw") ? LogMode::Raw :
                       (modeStr == "Timestamped") ? LogMode::Timestamped : LogMode::Plain;
        bool append = AppConfig::instance().resolveLogAppend(m_config.logAppend);
        m_logger->startLogging(chosen, mode, append, "individual");
        updateLogBadge();
    }
}

bool TerminalPane::isTabLogging() const {
    return m_logger ? m_logger->isLogging("tab_logging") : false;
}

bool TerminalPane::isIndividualLogging() const {
    return m_logger ? m_logger->isLogging("individual") : false;
}

bool TerminalPane::startIndividualLogging(const QString& filePath, LogMode mode, bool append) {
    if (!m_logger) return false;
    bool ok = m_logger->startLogging(filePath, mode, append, "individual");
    updateLogBadge();
    return ok;
}

void TerminalPane::stopIndividualLogging() {
    if (m_logger) {
        m_logger->stopLogging("individual");
        updateLogBadge();
    }
}

bool TerminalPane::startTabLogging(const QString& filePath, LogMode mode, bool append) {
    if (!m_logger) return false;
    bool ok = m_logger->startLogging(filePath, mode, append, "tab_logging");
    updateLogBadge();
    return ok;
}

void TerminalPane::stopTabLogging() {
    if (m_logger) {
        m_logger->stopLogging("tab_logging");
        updateLogBadge();
    }
}

void TerminalPane::updateLogBadge() {
    if (!m_logBadge || !m_logBtn || !m_logger) return;

    bool ind = isIndividualLogging();
    bool tab = isTabLogging();

    if (ind && tab) {
        m_logBadge->setText(QString("● REC ALL"));
        m_logBadge->setToolTip(QString("Individual: %1\nTab: %2")
                               .arg(m_logger->currentFilePath("individual"),
                                    m_logger->currentFilePath("tab_logging")));
        m_logBadge->setVisible(true);
        m_logBtn->setIcon(IconHelper::logActiveIcon());
    } else if (ind) {
        m_logBadge->setText(QString("● REC"));
        m_logBadge->setToolTip(m_logger->currentFilePath("individual"));
        m_logBadge->setVisible(true);
        m_logBtn->setIcon(IconHelper::logActiveIcon());
    } else if (tab) {
        m_logBadge->setText(QString("● REC"));
        m_logBadge->setToolTip(m_logger->currentFilePath("tab_logging"));
        m_logBadge->setVisible(true);
        m_logBtn->setIcon(IconHelper::logActiveIcon());
    } else {
        m_logBadge->setVisible(false);
        m_logBtn->setIcon(IconHelper::logIcon());
    }

    emit loggingStateChanged(ind || tab);
}

void TerminalPane::onLoggingStarted(const QString& filePath) {
    Q_UNUSED(filePath);
    updateLogBadge();
}

void TerminalPane::onLoggingStopped() {
    updateLogBadge();
}

void TerminalPane::onAuthPromptDetected(const QString& prompt, bool isTwoFactor) {
    if (isTwoFactor) {
        // If TOTP secret is present in session config or ConfigManager, auto-submit code directly!
        QString secret = m_config.totpSecret;
        if (secret.isEmpty()) {
            auto& cfgMgr = ConfigManager::instance();
            if (!m_config.id.isEmpty() && cfgMgr.hasSession(m_config.id)) {
                secret = cfgMgr.getSession(m_config.id).totpSecret;
            } else {
                for (const auto& s : cfgMgr.sessions()) {
                    if (s.host == m_config.host && (m_config.username.isEmpty() || s.username == m_config.username)) {
                        if (!s.totpSecret.isEmpty()) {
                            secret = s.totpSecret;
                            break;
                        }
                    }
                }
            }
        }

        if (!secret.isEmpty()) {
            QString code = TotpGenerator::generateTotp(secret);
            if (!code.isEmpty()) {
                m_backend->writeData(code.toUtf8() + "\r");
                return;
            }
        }

        // Only prompt if no 2FA secret is configured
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
        QString password = m_config.password;
        if (password.isEmpty()) {
            auto& cfgMgr = ConfigManager::instance();
            if (!m_config.id.isEmpty() && cfgMgr.hasSession(m_config.id)) {
                password = cfgMgr.getSession(m_config.id).password;
            } else {
                for (const auto& s : cfgMgr.sessions()) {
                    if (s.host == m_config.host && (m_config.username.isEmpty() || s.username == m_config.username)) {
                        if (!s.password.isEmpty()) {
                            password = s.password;
                            break;
                        }
                    }
                }
            }
        }

        if (!password.isEmpty()) {
            m_backend->writeData(password.toUtf8() + "\r");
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

} // namespace NiceTerm
