#ifndef NICETERM_TERMINALPANE_H
#define NICETERM_TERMINALPANE_H

#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include "../terminal/TerminalWidget.h"
#include "../backend/ITerminalBackend.h"
#include "../logging/SessionLogger.h"
#include "../core/SessionConfig.h"

namespace NiceTerm {

class TerminalPane : public QWidget {
    Q_OBJECT
public:
    explicit TerminalPane(const SessionConfig& config, QWidget* parent = nullptr);
    ~TerminalPane() override;

    TerminalWidget* terminalWidget() const { return m_terminalWidget; }
    ITerminalBackend* backend() const { return m_backend; }
    SessionLogger* logger() const { return m_logger; }
    SessionConfig config() const { return m_config; }
    QToolButton* reconnectButton() const { return m_reconnectBtn; }
    QToolButton* closeButton() const { return m_closeBtn; }

    void connectSession();
    void disconnectSession();
    void reconnect();
    void openSftpBrowser();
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
    void loggingStateChanged(bool active);
    void textCopied(const QString& summary);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onBackendDataReceived(const QByteArray& data);
    void onTerminalSendData(const QByteArray& data);
    void onTerminalResized(int rows, int cols);
    void onBackendConnected();
    void onBackendDisconnected(const QString& reason);
    void onBackendError(const QString& error);

    void onLoggingStarted(const QString& filePath);
    void onLoggingStopped();
    void onAuthPromptDetected(const QString& prompt, bool isTwoFactor);

private:
    void setupUi();

    SessionConfig m_config;
    TerminalWidget* m_terminalWidget = nullptr;
    ITerminalBackend* m_backend = nullptr;
    SessionLogger* m_logger = nullptr;

    // Header controls
    QWidget* m_headerWidget = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_statusDot = nullptr;
    QLabel* m_logBadge = nullptr;

    QToolButton* m_reconnectBtn = nullptr;
    QToolButton* m_sftpBtn = nullptr;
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
