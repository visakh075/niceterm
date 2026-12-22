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
    setAttribute(Qt::WA_StyledBackground, true);
    setupUi();
    applyTheme();
    connect(&ConfigManager::instance(), &ConfigManager::workspacesChanged, this, &WelcomeWidget::reloadWorkspaces);
    connect(&ConfigManager::instance(), &ConfigManager::configLoaded, this, [this]() {
        reloadWorkspaces();
        reloadSessions();
    });
}

void WelcomeWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    applyTheme();
}

void WelcomeWidget::setupUi() {
    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // Scroll Area to handle different window sizes gracefully
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);

    m_scrollContent = new QWidget(m_scrollArea);
    auto contentLayout = new QVBoxLayout(m_scrollContent);
    contentLayout->setContentsMargins(32, 28, 32, 32);
    contentLayout->setSpacing(24);
    contentLayout->setAlignment(Qt::AlignTop | Qt::AlignHCenter);

    // Centered Container with max width
    auto container = new QWidget(m_scrollContent);
    container->setMaximumWidth(840);
    container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(24);

    // 1. Hero Header
    containerLayout->addWidget(createHeaderSection());

    // 2. Quick Actions Section
    containerLayout->addWidget(createQuickActionsSection());

    // 3. Saved Workspaces Section
    containerLayout->addWidget(createSavedWorkspacesSection());

    // 4. Saved Sessions Section
    containerLayout->addWidget(createSavedSessionsSection());

    // 4. Keyboard Shortcuts Reference Section
    containerLayout->addWidget(createShortcutsSection());

    contentLayout->addWidget(container);
    m_scrollArea->setWidget(m_scrollContent);
    outerLayout->addWidget(m_scrollArea);
}

QWidget* WelcomeWidget::createHeaderSection() {
    auto header = new QWidget(this);
    auto layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(18);

    // Logo Icon
    m_appIconLabel = new QLabel(header);
    m_appIconLabel->setPixmap(IconHelper::appIcon().pixmap(52, 52));
    layout->addWidget(m_appIconLabel);

    // Title and Subtitle
    auto textLayout = new QVBoxLayout();
    textLayout->setSpacing(3);

    m_titleLabel = new QLabel("NiceTerm", header);
    textLayout->addWidget(m_titleLabel);

    m_subLabel = new QLabel("High-performance terminal emulator, SSH client, and remote workspace", header);
    textLayout->addWidget(m_subLabel);

    layout->addLayout(textLayout, 1);
    return header;
}

QWidget* WelcomeWidget::createQuickActionsSection() {
    auto section = new QWidget(this);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    m_quickStartLabel = new QLabel("QUICK START", section);
    layout->addWidget(m_quickStartLabel);

    auto grid = new QGridLayout();
    grid->setSpacing(12);

    m_actionCards.clear();

    // Card 1: Local Terminal
    auto card1 = createActionCard(
        []() { return IconHelper::localIcon(); },
        "New Local Terminal",
        "Open local shell environment",
        "Ctrl+Alt+T",
        [this]() { emit connectLocalRequested(); }
    );
    grid->addWidget(card1.card, 0, 0);
    m_actionCards.append(card1);

    // Card 2: New Remote Session
    auto card2 = createActionCard(
        []() { return IconHelper::sshIcon(); },
        "New Remote Session",
        "Configure SSH, Serial, or Socket",
        "Ctrl+N",
        [this]() { emit newSessionDialogRequested(); }
    );
    grid->addWidget(card2.card, 0, 1);
    m_actionCards.append(card2);

    // Card 3: SFTP File Browser
    auto card3 = createActionCard(
        []() { return IconHelper::sftpIcon(); },
        "SFTP File Browser",
        "Browse & transfer remote files",
        "Ctrl+Alt+S",
        [this]() { emit openSftpRequested(); }
    );
    grid->addWidget(card3.card, 1, 0);
    m_actionCards.append(card3);

    // Card 4: Import SSH Config
    auto card4 = createActionCard(
        []() { return IconHelper::folderOpenIcon(); },
        "Import SSH Config",
        "Import hosts from ~/.ssh/config",
        "",
        [this]() { emit importSshConfigRequested(); }
    );
    grid->addWidget(card4.card, 1, 1);
    m_actionCards.append(card4);

    layout->addLayout(grid);
    return section;
}

WelcomeWidget::ActionCardItem WelcomeWidget::createActionCard(
    std::function<QIcon()> iconGetter,
    const QString& title,
    const QString& desc,
    const QString& shortcut,
    std::function<void()> onClick)
{
    ActionCardItem item;
    item.iconGetter = iconGetter;
    item.card = new ClickableCard(std::move(onClick), this);
    item.card->setObjectName("actionCard");

    auto layout = new QHBoxLayout(item.card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(14);

    item.iconLabel = new QLabel(item.card);
    item.iconLabel->setPixmap(iconGetter().pixmap(26, 26));
    layout->addWidget(item.iconLabel);

    auto textLayout = new QVBoxLayout();
    textLayout->setSpacing(2);

    item.titleLabel = new QLabel(title, item.card);
    textLayout->addWidget(item.titleLabel);

    item.descLabel = new QLabel(desc, item.card);
    textLayout->addWidget(item.descLabel);

    layout->addLayout(textLayout, 1);

    if (!shortcut.isEmpty()) {
        item.shortcutBadge = new QLabel(shortcut, item.card);
        layout->addWidget(item.shortcutBadge);
    }

    return item;
}

QWidget* WelcomeWidget::createSavedWorkspacesSection() {
    auto section = new QWidget(this);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 0);

    m_savedWorkspacesLabel = new QLabel("SAVED WORKSPACES", section);
    headerLayout->addWidget(m_savedWorkspacesLabel);

    m_workspaceCountLabel = new QLabel("", section);
    headerLayout->addWidget(m_workspaceCountLabel);

    headerLayout->addStretch(1);
    layout->addLayout(headerLayout);

    m_workspacesLayout = new QVBoxLayout();
    m_workspacesLayout->setSpacing(8);
    layout->addLayout(m_workspacesLayout);

    return section;
}

QWidget* WelcomeWidget::createSavedSessionsSection() {
    auto section = new QWidget(this);
    auto layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 0);

    m_savedSessionsLabel = new QLabel("SAVED SESSIONS", section);
    headerLayout->addWidget(m_savedSessionsLabel);

    m_sessionCountLabel = new QLabel("", section);
    headerLayout->addWidget(m_sessionCountLabel);

    headerLayout->addStretch(1);

    m_newSessionBtn = new QToolButton(section);
    m_newSessionBtn->setText("New Session");
    m_newSessionBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_newSessionBtn->setIconSize(QSize(12, 12));
    m_newSessionBtn->setCursor(Qt::PointingHandCursor);
    connect(m_newSessionBtn, &QToolButton::clicked, this, &WelcomeWidget::newSessionDialogRequested);
    headerLayout->addWidget(m_newSessionBtn);

    layout->addLayout(headerLayout);

    m_sessionsLayout = new QVBoxLayout();
    m_sessionsLayout->setSpacing(8);
    layout->addLayout(m_sessionsLayout);

    return section;
}

QWidget* WelcomeWidget::createShortcutsSection() {
    m_shortcutsSection = new QFrame(this);
    m_shortcutsSection->setObjectName("shortcutsSection");

    auto layout = new QHBoxLayout(m_shortcutsSection);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(10);

    m_shortcutHints.clear();
    auto makeHint = [this, layout](const QString& key, const QString& action) {
        auto w = new QWidget(m_shortcutsSection);
        auto l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(6);

        auto k = new QLabel(key, w);
        l->addWidget(k);

        auto a = new QLabel(action, w);
        l->addWidget(a);

        layout->addWidget(w);
        m_shortcutHints.append({w, k, a});
    };

    makeHint("Ctrl+Shift+T", "New Tab");
    makeHint("Ctrl+Shift+E", "Split Right");
    makeHint("Ctrl+Shift+O", "Split Down");
    makeHint("Ctrl+Alt+S", "SFTP Browser");
    makeHint("Ctrl+W", "Close Tab");
    layout->addStretch(1);

    return m_shortcutsSection;
}

void WelcomeWidget::applyTheme() {
    const auto& c = Theme::colors();
    QFont guiFont = Theme::defaultGuiFont();
    setFont(guiFont);

    QString guiFamily = guiFont.family();
    auto parseFontPx = [](const QString& s, int fallback) {
        QString num = s;
        num.remove("px", Qt::CaseInsensitive).remove("pt", Qt::CaseInsensitive);
        bool ok = false;
        int v = num.trimmed().toInt(&ok);
        return (ok && v > 0) ? v : fallback;
    };
    int basePx = parseFontPx(c.fontSize, 11);
    int titlePx = basePx + 15;
    int cardTitlePx = basePx + 2;
    int smallPx = qMax(9, basePx - 2);
    QString monoFamily = c.terminalFontFamily.trimmed().isEmpty() ? QString("monospace") : c.terminalFontFamily;
    QString radius = c.borderRadius.isEmpty() ? "6px" : c.borderRadius;

    setStyleSheet(QString("WelcomeWidget, WelcomeWidget QWidget { font-family: \"%1\"; } WelcomeWidget { background-color: %2; }")
                      .arg(guiFamily, c.bgBase));

    // 1. ScrollArea & ScrollContent backgrounds
    if (m_scrollArea) {
        m_scrollArea->setStyleSheet(QString("QScrollArea { background-color: %1; border: none; }").arg(c.bgBase));
    }
    if (m_scrollContent) {
        m_scrollContent->setStyleSheet(QString("background-color: %1;").arg(c.bgBase));
    }

    // 2. Header Section
    if (m_appIconLabel) {
        m_appIconLabel->setStyleSheet("background: transparent;");
        m_appIconLabel->setPixmap(IconHelper::appIcon().pixmap(52, 52));
    }
    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: bold; color: %2; letter-spacing: 0.5px;").arg(titlePx).arg(c.textPrimary));
    }
    if (m_subLabel) {
        m_subLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(cardTitlePx).arg(c.textMuted));
    }

    // 3. Quick Actions Section
    if (m_quickStartLabel) {
        m_quickStartLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: bold; color: %2; letter-spacing: 0.5px;").arg(basePx).arg(c.textDim));
    }

    for (const auto& item : m_actionCards) {
        if (item.card) {
            item.card->setStyleSheet(QString(
                "QFrame#actionCard {"
                "  background-color: %1;"
                "  border: 1px solid %2;"
                "  border-radius: %3;"
                "  padding: 10px 14px;"
                "}"
                "QFrame#actionCard:hover {"
                "  background-color: %4;"
                "  border-color: %5;"
                "}"
                "QFrame#actionCard QLabel {"
                "  background: transparent;"
                "  background-color: transparent;"
                "}"
            ).arg(c.bgSurface, c.borderDefault, radius, c.bgElevated, c.borderActive));
        }
        if (item.iconLabel) {
            item.iconLabel->setStyleSheet("background: transparent;");
            if (item.iconGetter) {
                item.iconLabel->setPixmap(item.iconGetter().pixmap(26, 26));
            }
        }
        if (item.titleLabel) {
            item.titleLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: 600; color: %2;").arg(cardTitlePx).arg(c.textPrimary));
        }
        if (item.descLabel) {
            item.descLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(basePx).arg(c.textMuted));
        }
        if (item.shortcutBadge) {
            item.shortcutBadge->setStyleSheet(QString(
                "background-color: %1;"
                "color: %2;"
                "border: 1px solid %3;"
                "border-radius: %4;"
                "padding: 2px 6px;"
                "font-size: %5px;"
                "font-weight: 500;"
            ).arg(c.bgBase, c.textDim, c.borderDefault, radius).arg(smallPx));
        }
    }

    // 4. Saved Workspaces & Saved Sessions Section Headers
    if (m_savedWorkspacesLabel) {
        m_savedWorkspacesLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: bold; color: %2; letter-spacing: 0.5px;").arg(basePx).arg(c.textDim));
    }
    if (m_workspaceCountLabel) {
        m_workspaceCountLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(basePx).arg(c.textDim));
    }
    if (m_savedSessionsLabel) {
        m_savedSessionsLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: bold; color: %2; letter-spacing: 0.5px;").arg(basePx).arg(c.textDim));
    }
    if (m_sessionCountLabel) {
        m_sessionCountLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(basePx).arg(c.textDim));
    }
    if (m_newSessionBtn) {
        m_newSessionBtn->setIcon(IconHelper::plusIcon(QColor(c.accentBlue)));
        QColor hoverBg(c.accentBlue);
        hoverBg.setAlpha(25);
        m_newSessionBtn->setStyleSheet(QString(
            "QToolButton {"
            "  border: 1px solid %1;"
            "  background-color: transparent;"
            "  color: %2;"
            "  border-radius: %3;"
            "  padding: 3px 8px;"
            "  font-size: %4px;"
            "}"
            "QToolButton:hover {"
            "  background-color: rgba(%5, %6, %7, 0.1);"
            "  border-color: %2;"
            "}"
        ).arg(c.borderSubtle, c.accentBlue, radius).arg(basePx)
         .arg(hoverBg.red()).arg(hoverBg.green()).arg(hoverBg.blue()));
    }

    // 5. Shortcuts Reference Section
    if (m_shortcutsSection) {
        m_shortcutsSection->setStyleSheet(QString(
            "QFrame#shortcutsSection {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3;"
            "  padding: 10px 14px;"
            "}"
        ).arg(c.bgSurface, c.borderDefault, radius));
    }
    for (const auto& hint : m_shortcutHints) {
        if (hint.keyLabel) {
            hint.keyLabel->setStyleSheet(QString(
                "background-color: %1;"
                "color: %2;"
                "border: 1px solid %3;"
                "border-radius: %4;"
                "padding: 1px 5px;"
                "font-size: %5px;"
                "font-family: \"%6\";"
            ).arg(c.bgElevated, c.textSecondary, c.borderSubtle, radius).arg(smallPx).arg(monoFamily));
        }
        if (hint.actionLabel) {
            hint.actionLabel->setStyleSheet(QString(
                "background: transparent;"
                "border: none;"
                "padding: 0px;"
                "color: %1;"
                "font-size: %2px;"
            ).arg(c.textDim).arg(basePx));
        }
    }

    // 6. Reload Saved Workspace & Session Cards with updated colors
    reloadWorkspaces();
    reloadSessions();
}

void WelcomeWidget::reloadWorkspaces() {
    if (!m_workspacesLayout) return;

    QLayoutItem* item = nullptr;
    while ((item = m_workspacesLayout->takeAt(0)) != nullptr) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    auto workspaces = ConfigManager::instance().workspaces();
    if (m_workspaceCountLabel) {
        m_workspaceCountLabel->setText(QString("(%1)").arg(workspaces.size()));
    }

    if (workspaces.isEmpty()) {
        const auto& c = Theme::colors();
        QString radius = c.borderRadius.isEmpty() ? "8px" : c.borderRadius;

        auto emptyCard = new QFrame(this);
        emptyCard->setStyleSheet(QString(
            "QFrame {"
            "  background-color: %1;"
            "  border: 1px dashed %2;"
            "  border-radius: %3;"
            "  padding: 14px 18px;"
            "}"
            "QFrame QLabel {"
            "  background: transparent;"
            "  background-color: transparent;"
            "}"
        ).arg(c.bgSurface, c.borderDefault, radius));
        auto emptyLayout = new QHBoxLayout(emptyCard);
        emptyLayout->setAlignment(Qt::AlignCenter);
        emptyLayout->setSpacing(8);

        auto icon = new QLabel(emptyCard);
        icon->setStyleSheet("background: transparent;");
        icon->setPixmap(IconHelper::layoutIcon().pixmap(18, 18));
        emptyLayout->addWidget(icon);

        auto emptyText = new QLabel("No saved workspaces yet. Save your active tabs and splits from File -> Workspace -> Save.", emptyCard);
        emptyText->setStyleSheet(QString("background: transparent; color: %1; font-size: 12px;").arg(c.textDim));
        emptyLayout->addWidget(emptyText);

        m_workspacesLayout->addWidget(emptyCard);
        return;
    }

    for (const auto& ws : workspaces) {
        m_workspacesLayout->addWidget(createWorkspaceCard(ws));
    }
}

QWidget* WelcomeWidget::createWorkspaceCard(const WorkspaceConfig& ws) {
    const auto& c = Theme::colors();
    QString radius = c.borderRadius.isEmpty() ? "6px" : c.borderRadius;
    QString num = c.fontSize;
    num.remove("px", Qt::CaseInsensitive).remove("pt", Qt::CaseInsensitive);
    bool ok = false;
    int parsedPx = num.trimmed().toInt(&ok);
    int basePx = (ok && parsedPx > 0) ? parsedPx : 11;
    int cardTitlePx = basePx + 2;
    int smallPx = qMax(9, basePx - 2);
    bool dark = Theme::isDarkTheme();

    QString wsId = ws.id;
    auto card = new ClickableCard([this, wsId]() {
        emit openWorkspaceRequested(wsId);
    }, this);
    card->setObjectName("workspaceCard");
    card->setStyleSheet(QString(
        "QFrame#workspaceCard {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3;"
        "  padding: 8px 12px;"
        "}"
        "QFrame#workspaceCard:hover {"
        "  background-color: %4;"
        "  border-color: %5;"
        "}"
        "QFrame#workspaceCard QLabel {"
        "  background: transparent;"
        "  background-color: transparent;"
        "}"
    ).arg(c.bgSurface, c.borderDefault, radius, c.bgElevated, c.borderActive));

    auto layout = new QHBoxLayout(card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(12);

    auto badge = new QLabel("WORKSPACE", card);
    QColor col(c.accentBlue);
    QString badgeBg = QString("rgba(%1, %2, %3, 0.15)").arg(col.red()).arg(col.green()).arg(col.blue());
    QString badgeColor = dark ? c.accentBlueLight : c.accentBlueDark;
    QString badgeBorder = QString("rgba(%1, %2, %3, 0.3)").arg(col.red()).arg(col.green()).arg(col.blue());
    badge->setStyleSheet(QString(
        "border-radius: %4; padding: 2px 6px; font-size: %5px; font-weight: bold;"
        "background-color: %1; color: %2; border: 1px solid %3;"
    ).arg(badgeBg, badgeColor, badgeBorder, radius).arg(smallPx));
    layout->addWidget(badge);

    auto infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(2);

    auto nameLabel = new QLabel(ws.name, card);
    nameLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: 600; color: %2;").arg(cardTitlePx).arg(c.textPrimary));
    infoLayout->addWidget(nameLabel);

    QString details = QString("%1 tab(s), %2 pane(s)").arg(ws.tabs.size()).arg(ws.totalPaneCount());
    auto detailsLabel = new QLabel(details, card);
    detailsLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(basePx).arg(c.textMuted));
    infoLayout->addWidget(detailsLabel);

    layout->addLayout(infoLayout, 1);

    auto openBtn = new QPushButton(IconHelper::layoutIcon(QColor("#ffffff")), "Open", card);
    openBtn->setCursor(Qt::PointingHandCursor);
    openBtn->setStyleSheet(QString(
        "QPushButton {"
        "  background-color: %1;"
        "  color: #ffffff;"
        "  border: none;"
        "  border-radius: %3;"
        "  padding: 5px 14px;"
        "  font-size: %4px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover {"
        "  background-color: %2;"
        "}"
    ).arg(c.accentBlueDark, c.accentBlueHover, radius).arg(basePx));
    connect(openBtn, &QPushButton::clicked, this, [this, wsId]() {
        emit openWorkspaceRequested(wsId);
    });
    layout->addWidget(openBtn);

    return card;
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
        const auto& c = Theme::colors();
        QString radius = c.borderRadius.isEmpty() ? "8px" : c.borderRadius;

        auto emptyCard = new QFrame(this);
        emptyCard->setStyleSheet(QString(
            "QFrame {"
            "  background-color: %1;"
            "  border: 1px dashed %2;"
            "  border-radius: %3;"
            "  padding: 24px;"
            "}"
            "QFrame QLabel {"
            "  background: transparent;"
            "  background-color: transparent;"
            "}"
        ).arg(c.bgSurface, c.borderDefault, radius));
        auto emptyLayout = new QVBoxLayout(emptyCard);
        emptyLayout->setAlignment(Qt::AlignCenter);
        emptyLayout->setSpacing(6);

        auto icon = new QLabel(emptyCard);
        icon->setStyleSheet("background: transparent;");
        icon->setPixmap(IconHelper::sshIcon().pixmap(24, 24));
        icon->setAlignment(Qt::AlignCenter);
        emptyLayout->addWidget(icon);

        auto emptyText = new QLabel("No saved sessions yet. Create one or launch a local terminal.", emptyCard);
        emptyText->setStyleSheet(QString("background: transparent; color: %1; font-size: 12px;").arg(c.textDim));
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
    const auto& c = Theme::colors();
    QString radius = c.borderRadius.isEmpty() ? "6px" : c.borderRadius;
    QString num = c.fontSize;
    num.remove("px", Qt::CaseInsensitive).remove("pt", Qt::CaseInsensitive);
    bool ok = false;
    int parsedPx = num.trimmed().toInt(&ok);
    int basePx = (ok && parsedPx > 0) ? parsedPx : 11;
    int cardTitlePx = basePx + 2;
    int smallPx = qMax(9, basePx - 2);
    bool dark = Theme::isDarkTheme();

    auto card = new ClickableCard([this, config]() {
        emit connectSessionRequested(config);
    }, this);
    card->setObjectName("sessionCard");
    card->setStyleSheet(QString(
        "QFrame#sessionCard {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3;"
        "  padding: 8px 12px;"
        "}"
        "QFrame#sessionCard:hover {"
        "  background-color: %4;"
        "  border-color: %5;"
        "}"
        "QFrame#sessionCard QLabel {"
        "  background: transparent;"
        "  background-color: transparent;"
        "}"
    ).arg(c.bgSurface, c.borderDefault, radius, c.bgElevated, c.borderActive));

    auto layout = new QHBoxLayout(card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(12);

    // Protocol Badge
    auto badge = new QLabel(config.protocol.toUpper(), card);
    QString badgeBg;
    QString badgeColor;
    QString badgeBorder;
    if (config.protocol == "SSH") {
        QColor col(c.accentBlue);
        badgeBg = QString("rgba(%1, %2, %3, 0.15)").arg(col.red()).arg(col.green()).arg(col.blue());
        badgeColor = dark ? c.accentBlueLight : c.accentBlueDark;
        badgeBorder = QString("rgba(%1, %2, %3, 0.3)").arg(col.red()).arg(col.green()).arg(col.blue());
    } else if (config.protocol == "SFTP") {
        QColor col(c.statusGreen);
        badgeBg = QString("rgba(%1, %2, %3, 0.15)").arg(col.red()).arg(col.green()).arg(col.blue());
        badgeColor = c.statusGreen;
        badgeBorder = QString("rgba(%1, %2, %3, 0.3)").arg(col.red()).arg(col.green()).arg(col.blue());
    } else if (config.protocol == "Serial") {
        QColor col(c.statusYellow);
        badgeBg = QString("rgba(%1, %2, %3, 0.15)").arg(col.red()).arg(col.green()).arg(col.blue());
        badgeColor = dark ? c.statusYellow : QColor("#b45309").name();
        badgeBorder = QString("rgba(%1, %2, %3, 0.3)").arg(col.red()).arg(col.green()).arg(col.blue());
    } else {
        QColor defBg(c.textSecondary);
        badgeBg = QString("rgba(%1, %2, %3, 0.08)").arg(defBg.red()).arg(defBg.green()).arg(defBg.blue());
        badgeColor = c.textSecondary;
        badgeBorder = QString("rgba(%1, %2, %3, 0.15)").arg(defBg.red()).arg(defBg.green()).arg(defBg.blue());
    }
    badge->setStyleSheet(QString(
        "border-radius: %4; padding: 2px 6px; font-size: %5px; font-weight: bold;"
        "background-color: %1; color: %2; border: 1px solid %3;"
    ).arg(badgeBg, badgeColor, badgeBorder, radius).arg(smallPx));
    layout->addWidget(badge);

    // Session Info (Name & Target)
    auto infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(2);

    auto nameLabel = new QLabel(config.name, card);
    nameLabel->setStyleSheet(QString("background: transparent; font-size: %1px; font-weight: 600; color: %2;").arg(cardTitlePx).arg(c.textPrimary));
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
    detailsLabel->setStyleSheet(QString("background: transparent; font-size: %1px; color: %2;").arg(basePx).arg(c.textMuted));
    infoLayout->addWidget(detailsLabel);

    layout->addLayout(infoLayout, 1);

    // SFTP Action Button (only for remote SSH/SFTP sessions, never for Serial or Local)
    if (config.isRemoteSshOrSftp() && !config.host.trimmed().isEmpty()) {
        auto sftpBtn = new QPushButton("SFTP", card);
        sftpBtn->setIcon(IconHelper::sftpIcon());
        sftpBtn->setCursor(Qt::PointingHandCursor);
        sftpBtn->setStyleSheet(QString(
            "QPushButton {"
            "  background-color: %1;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: %7;"
            "  padding: 5px 12px;"
            "  font-size: %8px;"
            "}"
            "QPushButton:hover {"
            "  background-color: %4;"
            "  color: %5;"
            "  border-color: %6;"
            "}"
        ).arg(c.bgElevated, c.textMuted, c.borderSubtle, c.bgSurface, c.textPrimary, c.borderActive, radius).arg(basePx));
        connect(sftpBtn, &QPushButton::clicked, this, [this, config]() {
            emit openSftpRequested(config);
        });
        layout->addWidget(sftpBtn);
    }

    // Connect Button
    auto connectBtn = new QPushButton(IconHelper::linkIcon(QColor("#ffffff")), "Connect", card);
    connectBtn->setCursor(Qt::PointingHandCursor);
    connectBtn->setStyleSheet(QString(
        "QPushButton {"
        "  background-color: %1;"
        "  color: #ffffff;"
        "  border: none;"
        "  border-radius: %3;"
        "  padding: 5px 14px;"
        "  font-size: %4px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover {"
        "  background-color: %2;"
        "}"
    ).arg(c.accentBlueDark, c.accentBlueHover, radius).arg(basePx));
    connectBtn->setEnabled(true);
    connect(connectBtn, &QPushButton::clicked, this, [this, config]() {
        emit connectSessionRequested(config);
    });
    layout->addWidget(connectBtn);

    return card;
}

} // namespace NiceTerm
