#ifndef NICETERM_WELCOMEWIDGET_H
#define NICETERM_WELCOMEWIDGET_H

#include <QWidget>
#include <QList>
#include <QIcon>
#include <functional>
#include "../core/SessionConfig.h"

class QLabel;
class QVBoxLayout;
class QHBoxLayout;
class QGridLayout;
class QScrollArea;
class QToolButton;
class QFrame;

namespace NiceTerm {

class WelcomeWidget : public QWidget {
    Q_OBJECT
public:
    explicit WelcomeWidget(QWidget* parent = nullptr);
    ~WelcomeWidget() override = default;

public slots:
    void reloadSessions();
    void applyTheme();

signals:
    void connectLocalRequested();
    void connectSessionRequested(const SessionConfig& config);
    void newSessionDialogRequested();
    void openSftpRequested(const SessionConfig& config = SessionConfig());
    void importSshConfigRequested();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void setupUi();
    QWidget* createHeaderSection();
    QWidget* createQuickActionsSection();
    QWidget* createSavedSessionsSection();
    QWidget* createShortcutsSection();

    struct ActionCardItem {
        QFrame* card = nullptr;
        QLabel* iconLabel = nullptr;
        QLabel* titleLabel = nullptr;
        QLabel* descLabel = nullptr;
        QLabel* shortcutBadge = nullptr;
        std::function<QIcon()> iconGetter;
    };

    ActionCardItem createActionCard(std::function<QIcon()> iconGetter, const QString& title, const QString& desc,
                                   const QString& shortcut, std::function<void()> onClick);

    QWidget* createSessionCard(const SessionConfig& config);

    QScrollArea* m_scrollArea = nullptr;
    QWidget* m_scrollContent = nullptr;
    QLabel* m_appIconLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_subLabel = nullptr;

    QLabel* m_quickStartLabel = nullptr;
    QList<ActionCardItem> m_actionCards;

    QLabel* m_savedSessionsLabel = nullptr;
    QLabel* m_sessionCountLabel = nullptr;
    QToolButton* m_newSessionBtn = nullptr;
    QVBoxLayout* m_sessionsLayout = nullptr;

    QFrame* m_shortcutsSection = nullptr;
    struct ShortcutHint {
        QWidget* container = nullptr;
        QLabel* keyLabel = nullptr;
        QLabel* actionLabel = nullptr;
    };
    QList<ShortcutHint> m_shortcutHints;
};

} // namespace NiceTerm

#endif // NICETERM_WELCOMEWIDGET_H
