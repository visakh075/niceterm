#ifndef NICETERM_TERMINALPANE_H
#define NICETERM_TERMINALPANE_H

#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include "TerminalComponent.h"

namespace NiceTerm {

class SftpBrowserWidget;

class TerminalPane : public QWidget {
    Q_OBJECT
public:
    explicit TerminalPane(const SessionConfig& config, QWidget* parent = nullptr, bool autoConnect = true);
    ~TerminalPane() override;

    TerminalComponent* component() const { return m_component; }
    SftpBrowserWidget* sftpWidget() const { return m_sftpWidget; }
    bool isSftpPane() const { return m_sftpWidget != nullptr; }
    TerminalWidget* terminalWidget() const { return m_component ? m_component->terminalWidget() : nullptr; }
    ITerminalBackend* backend() const { return m_component ? m_component->backend() : nullptr; }
    SessionLogger* logger() const { return m_component ? m_component->logger() : nullptr; }
    SessionConfig config() const { return m_component ? m_component->config() : m_config; }
    QToolButton* reconnectButton() const { return m_reconnectBtn; }
    QToolButton* closeButton() const { return m_closeBtn; }

    void connectSession();
    void disconnectSession();
    void reconnect();
    void openSftpBrowser();
    void openPortManager();
    void populatePaneMenu(QMenu* menu);

    bool isActivePane() const { return m_isActive; }
    void setActivePane(bool active);
    void applyTheme();

    void toggleLogging();
    void startLoggingWithDialog();
    bool isTabLogging() const;
    bool isIndividualLogging() const;
    bool startIndividualLogging(const QString& filePath, LogMode mode = LogMode::Plain, bool append = true);
    void stopIndividualLogging();
    bool startTabLogging(const QString& filePath, LogMode mode = LogMode::Plain, bool append = true);
    void stopTabLogging();
    void updateLogBadge();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void duplicateRequested(TerminalPane* pane);
    void splitRequested(TerminalPane* pane, Qt::Orientation orientation);
    void detachRequested(TerminalPane* pane);
    void closeRequested(TerminalPane* pane);
    void paneFocused(TerminalPane* pane);
    void titleChanged(const QString& title);
    void firstOutputReceived();
    void loggingStateChanged(bool active);
    void textCopied(const QString& summary);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onBackendConnected();
    void onBackendDisconnected(const QString& reason);
    void onBackendError(const QString& error);

    void onLoggingStarted(const QString& filePath);
    void onLoggingStopped();

private:
    void setupUi();

    SessionConfig m_config;
    TerminalComponent* m_component = nullptr;
    SftpBrowserWidget* m_sftpWidget = nullptr;

    // Header controls
    QWidget* m_headerWidget = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_statusDot = nullptr;
    QLabel* m_logBadge = nullptr;

    QToolButton* m_reconnectBtn = nullptr;
    QToolButton* m_sftpBtn = nullptr;
    QToolButton* m_portsBtn = nullptr;
    QToolButton* m_duplicateBtn = nullptr;
    QToolButton* m_splitVBtn = nullptr;
    QToolButton* m_splitHBtn = nullptr;
    QToolButton* m_logBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;

    bool m_isActive = false;
    QPoint m_dragStartPos;
};

} // namespace NiceTerm

#endif // NICETERM_TERMINALPANE_H
