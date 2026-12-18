#include "TerminalPane.h"
#include "MainWindow.h"
#include "IconHelper.h"
#include "SftpBrowserDialog.h"
#include "PortForwardDialog.h"
#include "Theme.h"
#include "../backend/SshBackend.h"
#include "../core/ConfigManager.h"
#include <QMessageBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>
#include <QStyleOption>
#include <QPainter>
#include <QDrag>
#include <QMimeData>
#include <QApplication>
#include <QDataStream>

namespace NiceTerm {

TerminalPane::TerminalPane(const SessionConfig& config, QWidget* parent, bool autoConnect)
    : QWidget(parent), m_config(config)
{
    if (m_config.protocol.compare("SFTP", Qt::CaseInsensitive) == 0) {
        m_sftpWidget = new SftpBrowserWidget(m_config, this, autoConnect);
    } else {
        m_component = new TerminalComponent(m_config, this);

        connect(m_component, &TerminalComponent::connected, this, &TerminalPane::onBackendConnected);
        connect(m_component, &TerminalComponent::firstOutputReceived, this, &TerminalPane::firstOutputReceived);
        connect(m_component, &TerminalComponent::disconnected, this, &TerminalPane::onBackendDisconnected);
        connect(m_component, &TerminalComponent::errorOccurred, this, &TerminalPane::onBackendError);
        connect(m_component, &TerminalComponent::titleChanged, this, &TerminalPane::titleChanged);
        connect(m_component, &TerminalComponent::textCopied, this, &TerminalPane::textCopied);
        connect(m_component, &TerminalComponent::contextMenuRequested, this, [this](QMenu* menu) {
            if (menu) {
                menu->addSeparator();
                populatePaneMenu(menu);
            }
        });
        connect(m_component, &TerminalComponent::loggingStarted, this, &TerminalPane::onLoggingStarted);
        connect(m_component, &TerminalComponent::loggingStopped, this, &TerminalPane::onLoggingStopped);

        connect(m_component, &TerminalComponent::filesDropped, this, [this](const QStringList& localFiles) {
            auto btn = QMessageBox::question(this, "SFTP File Upload",
                QString("Upload %1 dropped file(s) to remote server (%2) via SFTP?")
                .arg(localFiles.size()).arg(this->config().host),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (btn == QMessageBox::Yes) {
                auto mainWin = qobject_cast<MainWindow*>(window());
                if (mainWin) {
                    if (auto sftp = mainWin->openSftpSession(this->config())) {
                        sftp->onFilesDropped(localFiles);
                    }
                } else {
                    auto dialog = new SftpBrowserDialog(this->config(), this);
                    dialog->show();
                    dialog->onFilesDropped(localFiles);
                }
            }
        });
    }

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
    QString titleText = isSftpPane()
        ? QString("SFTP: %1").arg(m_config.name.isEmpty() ? m_config.host : m_config.name)
        : m_config.name;
    m_titleLabel = new QLabel(titleText, m_headerWidget);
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
    m_statusDot->setStyleSheet(Theme::statusDotStyle(isSftpPane() ? StatusState::Connected : StatusState::Connecting));
    m_statusDot->setToolTip(isSftpPane() ? "SFTP" : "Connecting...");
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

    // SFTP File Browser Button & Port Manager Button (for SSH terminal sessions only)
    if (!isSftpPane() && m_config.isRemoteSshOrSftp()) {
        m_sftpBtn = makeIconButton(IconHelper::sftpIcon(), "Open SFTP File Browser");
        connect(m_sftpBtn, &QToolButton::clicked, this, &TerminalPane::openSftpBrowser);

        m_portsBtn = makeIconButton(IconHelper::linkIcon(), "Manage Live Port Forwards");
        connect(m_portsBtn, &QToolButton::clicked, this, &TerminalPane::openPortManager);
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

    // Session Log Toggle (terminal panes only)
    if (!isSftpPane()) {
        m_logBtn = makeIconButton(IconHelper::logIcon(), "Toggle Session Logging");
        connect(m_logBtn, &QToolButton::clicked, this, &TerminalPane::toggleLogging);
    }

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
    if (m_sftpWidget) {
        mainLayout->addWidget(m_sftpWidget, 1);
    } else if (m_component) {
        mainLayout->addWidget(m_component, 1);
    }
}

void TerminalPane::setActivePane(bool active) {
    m_isActive = active;
    m_headerWidget->setStyleSheet(Theme::paneHeaderStyle(active));
    setStyleSheet(Theme::paneBorderStyle(active));
    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(Theme::paneTitleStyle(active));
    }
    if (active) {
        if (m_component) m_component->setFocus();
        else if (m_sftpWidget) m_sftpWidget->setFocus();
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
    if (m_portsBtn) {
        m_portsBtn->setIcon(IconHelper::linkIcon());
        m_portsBtn->setStyleSheet(Theme::headerIconButtonStyle());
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
        m_logBtn->setIcon(m_component && m_component->isLogging() ? IconHelper::logActiveIcon() : IconHelper::logIcon());
        m_logBtn->setStyleSheet(Theme::headerIconButtonStyle());
    }
    if (m_closeBtn) {
        m_closeBtn->setIcon(IconHelper::closeIcon());
        m_closeBtn->setStyleSheet(Theme::paneCloseButtonStyle());
    }
    if (m_statusDot) {
        StatusState st = (isSftpPane() || (m_component && m_component->isConnected()))
            ? StatusState::Connected
            : StatusState::Disconnected;
        m_statusDot->setStyleSheet(Theme::statusDotStyle(st));
    }
    if (m_logBadge) {
        m_logBadge->setStyleSheet(Theme::paneLogBadgeStyle());
    }
    if (m_component) {
        m_component->applyTheme();
    }
    if (m_sftpWidget) {
        m_sftpWidget->applyTheme();
    }
}

QSize TerminalPane::sizeHint() const {
    if (m_component) {
        QSize termHint = m_component->sizeHint();
        return QSize(termHint.width(), termHint.height() + 26);
    }
    return QSize(640, 426);
}

QSize TerminalPane::minimumSizeHint() const {
    if (m_component) {
        QSize termMin = m_component->minimumSizeHint();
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
                    p.drawText(pixmap.rect().adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, config().name);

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
        mainWin->openSftpSession(config());
    } else {
        auto dialog = new SftpBrowserDialog(config(), this);
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    }
}

void TerminalPane::openPortManager() {
    auto sshBackend = qobject_cast<SshBackend*>(backend());
    if (!sshBackend) return;
    PortForwardDialog dlg(sshBackend, config(), this);
    dlg.exec();
}

void TerminalPane::populatePaneMenu(QMenu* menu) {
    if (!menu) return;

    if (m_component && !m_component->isConnected()) {
        menu->addAction(IconHelper::refreshIcon(Theme::defaultIconColorAccent()), "Reconnect Session", this, &TerminalPane::reconnect);
        menu->addSeparator();
    }
    if (config().isRemoteSshOrSftp()) {
        menu->addAction(IconHelper::sftpIcon(), "Open SFTP File Browser...", this, &TerminalPane::openSftpBrowser);
        if (!isSftpPane()) {
            menu->addAction(IconHelper::linkIcon(), "Manage Live Port Forwards...", this, &TerminalPane::openPortManager);
        }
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
    bool logging = m_component && m_component->isLogging();
    menu->addAction(logging ? IconHelper::logActiveIcon() : IconHelper::logIcon(),
                    logging ? "Stop Logging" : "Start Logging...", this, &TerminalPane::toggleLogging);
    menu->addSeparator();
    if (auto tw = terminalWidget()) {
        menu->addAction("Clear Screen", tw, &TerminalWidget::clearScreen);
        menu->addAction("Clear Scrollback", tw, &TerminalWidget::clearScrollback);
    }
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
    if (isSftpPane()) {
        return;
    }
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connecting));
    m_statusDot->setToolTip("Connecting...");
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(false);
    }
    if (m_component) {
        m_component->connectSession();
    }
}

void TerminalPane::disconnectSession() {
    if (m_component) {
        m_component->disconnectSession();
    }
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(true);
    }
}

void TerminalPane::reconnect() {
    connectSession();
}

void TerminalPane::onBackendConnected() {
    m_statusDot->setStyleSheet(Theme::statusDotStyle(StatusState::Connected));
    m_statusDot->setToolTip("Connected");
    if (m_reconnectBtn) {
        m_reconnectBtn->setVisible(false);
    }
    updateLogBadge();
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
    if (m_component) {
        m_component->toggleLogging();
        updateLogBadge();
    }
}

void TerminalPane::startLoggingWithDialog() {
    if (m_component) {
        m_component->startLoggingWithDialog();
        updateLogBadge();
    }
}

bool TerminalPane::isTabLogging() const {
    return m_component ? m_component->isLogging("tab_logging") : false;
}

bool TerminalPane::isIndividualLogging() const {
    return m_component ? m_component->isLogging("individual") : false;
}

bool TerminalPane::startIndividualLogging(const QString& filePath, LogMode mode, bool append) {
    if (!m_component) return false;
    bool ok = m_component->startLogging(filePath, mode, append, "individual");
    updateLogBadge();
    return ok;
}

void TerminalPane::stopIndividualLogging() {
    if (m_component) {
        m_component->stopLogging("individual");
        updateLogBadge();
    }
}

bool TerminalPane::startTabLogging(const QString& filePath, LogMode mode, bool append) {
    if (!m_component) return false;
    bool ok = m_component->startLogging(filePath, mode, append, "tab_logging");
    updateLogBadge();
    return ok;
}

void TerminalPane::stopTabLogging() {
    if (m_component) {
        m_component->stopLogging("tab_logging");
        updateLogBadge();
    }
}

void TerminalPane::updateLogBadge() {
    if (!m_logBadge || !m_logBtn || !m_component) return;

    bool ind = isIndividualLogging();
    bool tab = isTabLogging();

    if (ind && tab) {
        m_logBadge->setText(QString("● REC ALL"));
        m_logBadge->setToolTip(QString("Individual: %1\nTab: %2")
                               .arg(m_component->currentLogFile("individual"),
                                    m_component->currentLogFile("tab_logging")));
        m_logBadge->setVisible(true);
        m_logBtn->setIcon(IconHelper::logActiveIcon());
    } else if (ind) {
        m_logBadge->setText(QString("● REC"));
        m_logBadge->setToolTip(m_component->currentLogFile("individual"));
        m_logBadge->setVisible(true);
        m_logBtn->setIcon(IconHelper::logActiveIcon());
    } else if (tab) {
        m_logBadge->setText(QString("● REC"));
        m_logBadge->setToolTip(m_component->currentLogFile("tab_logging"));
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

} // namespace NiceTerm
