#include "WelcomeWidget.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/ConfigManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QToolButton>
#include <QPushButton>
#include <QScrollArea>
#include <QFrame>
#include <QMouseEvent>
#include <QFileInfo>

namespace NiceTerm {

namespace {

class ClickableCard : public QFrame {
public:
    explicit ClickableCard(std::function<void()> onClick, QWidget* parent = nullptr)
        : QFrame(parent), m_onClick(std::move(onClick))
    {
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && m_onClick) {
            m_onClick();
            event->accept();
            return;
        }
        QFrame::mousePressEvent(event);
    }

private:
    std::function<void()> m_onClick;
};

} // namespace

WelcomeWidget::WelcomeWidget(QWidget* parent) : QWidget(parent) {
    setupUi();
    reloadSessions();
}

void WelcomeWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    reloadSessions();
}

void WelcomeWidget::setupUi() {
    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // Scroll Area to handle different window sizes gracefully
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background-color: #121214; border: none; }");

    auto scrollContent = new QWidget(scrollArea);
    scrollContent->setStyleSheet("background-color: #121214;");
    auto contentLayout = new QVBoxLayout(scrollContent);
    contentLayout->setContentsMargins(32, 28, 32, 32);
    contentLayout->setSpacing(24);
    contentLayout->setAlignment(Qt::AlignTop | Qt::AlignHCenter);

    // Centered Container with max width
    auto container = new QWidget(scrollContent);
    container->setMaximumWidth(840);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(24);

    // 1. Hero Header
    containerLayout->addWidget(createHeaderSection());

    // 2. Quick Actions Section
    containerLayout->addWidget(createQuickActionsSection());

    // 3. Saved Sessions Section
    containerLayout->addWidget(createSavedSessionsSection());

    // 4. Keyboard Shortcuts Reference Section
    containerLayout->addWidget(createShortcutsSection());

    contentLayout->addWidget(container);
    scrollArea->setWidget(scrollContent);
    outerLayout->addWidget(scrollArea);
}

QWidget* WelcomeWidget::createHeaderSection() {
    auto header = new QWidget(this);
    auto layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(18);

    // Logo Icon
    auto iconLabel = new QLabel(header);
    iconLabel->setPixmap(IconHelper::appIcon().pixmap(52, 52));
    layout->addWidget(iconLabel);

    // Title and Subtitle
    auto textLayout = new QVBoxLayout();
    textLayout->setSpacing(3);

    auto titleLabel = new QLabel("NiceTerm", header);
    titleLabel->setStyleSheet("font-size: 26px; font-weight: bold; color: #ffffff; letter-spacing: 0.5px;");
    textLayout->addWidget(titleLabel);

    auto subLabel = new QLabel("High-performance terminal emulator, SSH client, and remote workspace", header);
    subLabel->setStyleSheet("font-size: 13px; color: #a1a1aa;");
    textLayout->addWidget(subLabel);

    layout->addLayout(textLayout, 1);
    return header;
}

QWidget* WelcomeWidget::createQuickActionsSection() {
    auto section = new QWidget(this);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto label = new QLabel("QUICK START", section);
    label->setStyleSheet("font-size: 11px; font-weight: bold; color: #71717a; letter-spacing: 0.5px;");
    layout->addWidget(label);

    auto grid = new QGridLayout();
    grid->setSpacing(12);

    // Card 1: Local Terminal
    grid->addWidget(createActionCard(
        IconHelper::localIcon(),
        "New Local Terminal",
        "Open local shell environment",
        "Ctrl+Alt+T",
        [this]() { emit connectLocalRequested(); }
    ), 0, 0);

    // Card 2: New Remote Session
    grid->addWidget(createActionCard(
        IconHelper::sshIcon(),
        "New Remote Session",
        "Configure SSH, Serial, or Socket",
        "Ctrl+N",
        [this]() { emit newSessionDialogRequested(); }
    ), 0, 1);

    // Card 3: SFTP File Browser
    grid->addWidget(createActionCard(
        IconHelper::sftpIcon(),
        "SFTP File Browser",
        "Browse & transfer remote files",
        "Ctrl+Alt+S",
        [this]() { emit openSftpRequested(); }
    ), 1, 0);

    // Card 4: Import SSH Config
    grid->addWidget(createActionCard(
        IconHelper::folderOpenIcon(),
        "Import SSH Config",
        "Import hosts from ~/.ssh/config",
        "",
        [this]() { emit importSshConfigRequested(); }
    ), 1, 1);

    layout->addLayout(grid);
    return section;
}

QWidget* WelcomeWidget::createActionCard(const QIcon& icon, const QString& title, const QString& desc,
                                        const QString& shortcut, std::function<void()> onClick) {
    auto card = new ClickableCard(std::move(onClick), this);
    card->setObjectName("actionCard");
    card->setStyleSheet(
        "QFrame#actionCard {"
        "  background-color: #1a1a1e;"
        "  border: 1px solid #27272a;"
        "  border-radius: 8px;"
        "  padding: 10px 14px;"
        "}"
        "QFrame#actionCard:hover {"
        "  background-color: #222226;"
        "  border-color: #3b82f6;"
        "}"
    );

    auto layout = new QHBoxLayout(card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(14);

    auto iconLabel = new QLabel(card);
    iconLabel->setPixmap(icon.pixmap(26, 26));
    layout->addWidget(iconLabel);

    auto textLayout = new QVBoxLayout();
    textLayout->setSpacing(2);

    auto titleLabel = new QLabel(title, card);
    titleLabel->setStyleSheet("font-size: 13px; font-weight: 600; color: #ffffff;");
    textLayout->addWidget(titleLabel);

    auto descLabel = new QLabel(desc, card);
    descLabel->setStyleSheet("font-size: 11px; color: #a1a1aa;");
    textLayout->addWidget(descLabel);

    layout->addLayout(textLayout, 1);

    if (!shortcut.isEmpty()) {
        auto shortcutBadge = new QLabel(shortcut, card);
        shortcutBadge->setStyleSheet(
            "background-color: rgba(255, 255, 255, 0.05);"
            "color: #71717a;"
            "border: 1px solid #27272a;"
            "border-radius: 4px;"
            "padding: 2px 6px;"
            "font-size: 10px;"
            "font-weight: 500;"
        );
        layout->addWidget(shortcutBadge);
    }

    return card;
}

QWidget* WelcomeWidget::createSavedSessionsSection() {
    auto section = new QWidget(this);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 0);

    auto label = new QLabel("SAVED SESSIONS", section);
    label->setStyleSheet("font-size: 11px; font-weight: bold; color: #71717a; letter-spacing: 0.5px;");
    headerLayout->addWidget(label);

    m_sessionCountLabel = new QLabel("", section);
    m_sessionCountLabel->setStyleSheet("font-size: 11px; color: #71717a;");
    headerLayout->addWidget(m_sessionCountLabel);

    headerLayout->addStretch(1);

    auto newBtn = new QToolButton(section);
    newBtn->setText("+ New Session");
    newBtn->setCursor(Qt::PointingHandCursor);
    newBtn->setStyleSheet(
        "QToolButton {"
        "  border: 1px solid #3f3f46;"
        "  background-color: transparent;"
        "  color: #38bdf8;"
        "  border-radius: 4px;"
        "  padding: 3px 8px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:hover {"
        "  background-color: rgba(56, 189, 248, 0.1);"
        "  border-color: #38bdf8;"
        "}"
    );
    connect(newBtn, &QToolButton::clicked, this, &WelcomeWidget::newSessionDialogRequested);
    headerLayout->addWidget(newBtn);

    layout->addLayout(headerLayout);

    m_sessionsLayout = new QVBoxLayout();
    m_sessionsLayout->setSpacing(8);
    layout->addLayout(m_sessionsLayout);

    return section;
}

void WelcomeWidget::reloadSessions() {
    if (!m_sessionsLayout) return;

    // Clear existing session cards
    QLayoutItem* item = nullptr;
    while ((item = m_sessionsLayout->takeAt(0)) != nullptr) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    auto sessions = ConfigManager::instance().sessions();
    if (m_sessionCountLabel) {
        m_sessionCountLabel->setText(QString("(%1)").arg(sessions.size()));
    }

    if (sessions.isEmpty()) {
        auto emptyCard = new QFrame(this);
        emptyCard->setStyleSheet(
            "QFrame {"
            "  background-color: #1a1a1e;"
            "  border: 1px dashed #27272a;"
            "  border-radius: 8px;"
            "  padding: 24px;"
            "}"
        );
        auto emptyLayout = new QVBoxLayout(emptyCard);
        emptyLayout->setAlignment(Qt::AlignCenter);
        emptyLayout->setSpacing(6);

        auto icon = new QLabel(emptyCard);
        icon->setPixmap(IconHelper::sshIcon().pixmap(24, 24));
        icon->setAlignment(Qt::AlignCenter);
        emptyLayout->addWidget(icon);

        auto emptyText = new QLabel("No saved sessions yet. Create one or launch a local terminal.", emptyCard);
        emptyText->setStyleSheet("color: #71717a; font-size: 12px;");
        emptyText->setAlignment(Qt::AlignCenter);
        emptyLayout->addWidget(emptyText);

        m_sessionsLayout->addWidget(emptyCard);
        return;
    }

    // Populate session cards
    for (const auto& config : sessions) {
        m_sessionsLayout->addWidget(createSessionCard(config));
    }
}

QWidget* WelcomeWidget::createSessionCard(const SessionConfig& config) {
    auto card = new ClickableCard([this, config]() {
        emit connectSessionRequested(config);
    }, this);
    card->setObjectName("sessionCard");
    card->setStyleSheet(
        "QFrame#sessionCard {"
        "  background-color: #1a1a1e;"
        "  border: 1px solid #27272a;"
        "  border-radius: 6px;"
        "  padding: 8px 12px;"
        "}"
        "QFrame#sessionCard:hover {"
        "  background-color: #222226;"
        "  border-color: #3b82f6;"
        "}"
    );

    auto layout = new QHBoxLayout(card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(12);

    // Protocol Badge
    auto badge = new QLabel(config.protocol.toUpper(), card);
    QString badgeStyle = "border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: bold;";
    if (config.protocol == "SSH") {
        badgeStyle += "background-color: rgba(59, 130, 246, 0.15); color: #60a5fa; border: 1px solid rgba(59, 130, 246, 0.3);";
    } else if (config.protocol == "SFTP") {
        badgeStyle += "background-color: rgba(20, 184, 166, 0.15); color: #2dd4bf; border: 1px solid rgba(20, 184, 166, 0.3);";
    } else if (config.protocol == "Serial") {
        badgeStyle += "background-color: rgba(234, 179, 8, 0.15); color: #facc15; border: 1px solid rgba(234, 179, 8, 0.3);";
    } else {
        badgeStyle += "background-color: rgba(255, 255, 255, 0.08); color: #e4e4e7; border: 1px solid rgba(255, 255, 255, 0.15);";
    }
    badge->setStyleSheet(badgeStyle);
    layout->addWidget(badge);

    // Session Info (Name & Target)
    auto infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(2);

    auto nameLabel = new QLabel(config.name, card);
    nameLabel->setStyleSheet("font-size: 13px; font-weight: 600; color: #ffffff;");
    infoLayout->addWidget(nameLabel);

    QString details;
    if (config.protocol == "Serial") {
        details = QString("%1 (%2 baud)").arg(config.portName.isEmpty() ? "Serial Port" : config.portName).arg(config.baudRate);
    } else if (config.protocol == "Local") {
        details = config.localShell.isEmpty() ? "Default local shell" : config.localShell;
    } else {
        QString hostStr = config.host;
        if (!config.username.isEmpty()) hostStr = config.username + "@" + hostStr;
        if (config.port > 0 && config.port != 22) hostStr += ":" + QString::number(config.port);
        details = hostStr;
    }

    auto detailsLabel = new QLabel(details, card);
    detailsLabel->setStyleSheet("font-size: 11px; color: #a1a1aa;");
    infoLayout->addWidget(detailsLabel);

    layout->addLayout(infoLayout, 1);

    // SFTP Action Button (only for remote SSH/SFTP sessions, never for Serial or Local)
    if (config.isRemoteSshOrSftp() && !config.host.trimmed().isEmpty()) {
        auto sftpBtn = new QPushButton("SFTP", card);
        sftpBtn->setIcon(IconHelper::sftpIcon());
        sftpBtn->setCursor(Qt::PointingHandCursor);
        sftpBtn->setStyleSheet(
            "QPushButton {"
            "  background-color: rgba(255, 255, 255, 0.06);"
            "  color: #a1a1aa;"
            "  border: 1px solid #3f3f46;"
            "  border-radius: 4px;"
            "  padding: 4px 10px;"
            "  font-size: 11px;"
            "}"
            "QPushButton:hover {"
            "  background-color: rgba(255, 255, 255, 0.12);"
            "  color: #ffffff;"
            "}"
        );
        connect(sftpBtn, &QPushButton::clicked, this, [this, config]() {
            emit openSftpRequested(config);
        });
        layout->addWidget(sftpBtn);
    }

    // Connect Button
    auto connectBtn = new QPushButton("Connect", card);
    connectBtn->setCursor(Qt::PointingHandCursor);
    connectBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: #2563eb;"
        "  color: #ffffff;"
        "  border: none;"
        "  border-radius: 4px;"
        "  padding: 5px 14px;"
        "  font-size: 11px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover {"
        "  background-color: #1d4ed8;"
        "}"
    );
    connect(connectBtn, &QPushButton::clicked, this, [this, config]() {
        emit connectSessionRequested(config);
    });
    layout->addWidget(connectBtn);

    return card;
}

QWidget* WelcomeWidget::createShortcutsSection() {
    auto section = new QFrame(this);
    section->setStyleSheet(
        "QFrame {"
        "  background-color: #18181b;"
        "  border: 1px solid #27272a;"
        "  border-radius: 6px;"
        "  padding: 10px 14px;"
        "}"
    );

    auto layout = new QHBoxLayout(section);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(18);

    auto makeHint = [section](const QString& key, const QString& action) -> QWidget* {
        auto w = new QWidget(section);
        auto l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(6);

        auto k = new QLabel(key, w);
        k->setStyleSheet(
            "background-color: rgba(255, 255, 255, 0.08);"
            "color: #e4e4e7;"
            "border: 1px solid #3f3f46;"
            "border-radius: 3px;"
            "padding: 1px 5px;"
            "font-size: 10px;"
            "font-family: monospace;"
        );
        l->addWidget(k);

        auto a = new QLabel(action, w);
        a->setStyleSheet("color: #71717a; font-size: 11px;");
        l->addWidget(a);

        return w;
    };

    layout->addWidget(makeHint("Ctrl+Shift+T", "New Tab"));
    layout->addWidget(makeHint("Ctrl+Shift+E", "Split Right"));
    layout->addWidget(makeHint("Ctrl+Shift+O", "Split Down"));
    layout->addWidget(makeHint("Ctrl+Alt+S", "SFTP Browser"));
    layout->addWidget(makeHint("Ctrl+W", "Close Tab"));
    layout->addStretch(1);

    return section;
}

} // namespace NiceTerm
