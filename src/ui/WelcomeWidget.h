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

namespace NiceTerm {

class WelcomeWidget : public QWidget {
    Q_OBJECT
public:
    explicit WelcomeWidget(QWidget* parent = nullptr);
    ~WelcomeWidget() override = default;

public slots:
    void reloadSessions();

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

    QWidget* createActionCard(const QIcon& icon, const QString& title, const QString& desc,
                             const QString& shortcut, std::function<void()> onClick);

    QWidget* createSessionCard(const SessionConfig& config);

    QVBoxLayout* m_sessionsLayout = nullptr;
    QLabel* m_sessionCountLabel = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_WELCOMEWIDGET_H
