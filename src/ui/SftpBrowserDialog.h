#ifndef NICETERM_SFTPBROWSERDIALOG_H
#define NICETERM_SFTPBROWSERDIALOG_H

#include <QDialog>
#include <QDockWidget>
#include <QPointer>
#include <QTabWidget>
#include <QTableWidget>
#include <QLineEdit>
#include <QToolButton>
#include <QLabel>
#include <QProgressBar>
#include <QSpinBox>
#include <QMenu>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMouseEvent>
#include <QCloseEvent>
#include <QList>
#include <QStyledItemDelegate>
#include <QPainter>
#include "../backend/SftpClient.h"
#include "../core/SessionConfig.h"

namespace NiceTerm {

class TransferProgressDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit TransferProgressDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

class SftpFileTableWidget : public QTableWidget {
    Q_OBJECT
public:
    explicit SftpFileTableWidget(QWidget* parent = nullptr);

signals:
    void filesDropped(const QStringList& localFilePaths);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
};

struct SftpTransferItem {
    QString id;
    QString fileName;
    QString filePath;
    QString localPath;
    bool isUpload = false;
    bool isDirectory = false;
    qint64 totalBytes = 0;
    qint64 bytesTransferred = 0;
    QString status = "Queued"; // Queued, Transferring, Paused, Completed, Failed, Cancelled
    QString error;
};

class SftpBrowserWidget : public QWidget {
    Q_OBJECT
public:
    explicit SftpBrowserWidget(const SessionConfig& config, QWidget* parent = nullptr, bool autoConnect = true);
    ~SftpBrowserWidget() override;

    const SessionConfig& config() const { return m_config; }
    SftpClient* client() const { return m_client; }
    QString currentDirectory() const { return m_client ? m_client->currentDirectory() : QString(); }

public slots:
    void navigateTo(const QString& path);
    void onFilesDropped(const QStringList& localPaths);
    void applyTheme();

signals:
    void closeRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    // Files Tab slots
    void onDirectoryListed(const QString& path, const QList<SftpFileInfo>& files);
    void onOperationStarted(const QString& description);
    void onOperationFinished(const QString& description, bool success, const QString& errorMessage);
    void onPathReturnPressed();
    void onUpClicked();
    void onHomeClicked();
    void onRefreshClicked();
    void onNewFolderClicked();
    void onNewSymlinkClicked();
    void onUploadClicked();
    void onDownloadClicked();
    void onDeleteClicked();
    void onRenameClicked();
    void onChmodClicked();
    void onCopyPathClicked();
    void onFilterTextChanged(const QString& filterText);
    void onItemDoubleClicked(QTableWidgetItem* item);
    void onContextMenuRequested(const QPoint& pos);

    // Transfers Tab slots
    void onTransferStarted(const QString& id, const QString& fileName, bool isUpload);
    void onTransferProgress(const TransferProgress& progress);
    void onTransferFinished(const QString& id, const QString& filePath, bool isUpload, bool success, const QString& errorMessage);
    void onTransferPaused(const QString& id, const QString& filePath);
    void onTransferResumed(const QString& id, const QString& filePath);

    void onPauseResumeClicked();
    void onRetryFailedClicked();
    void onClearTransfersClicked();
    void onCancelTransfersClicked();
    void onTransfersContextMenuRequested(const QPoint& pos);

private:
    void setupUi();
    QWidget* createFilesTab();
    QWidget* createTransfersTab();
    QWidget* createBottomStatusBar();

    void populateTable(const QList<SftpFileInfo>& files);
    SftpFileInfo* fileInfoFromRow(int row);
    QList<SftpFileInfo> selectedFiles();

    void addTransferRecord(const QString& id, const QString& fileName, const QString& filePath, const QString& localPath, bool isUpload, bool isDirectory, qint64 totalBytes);
    int findRowByTransferId(const QString& id) const;
    SftpTransferItem* findTransferById(const QString& id);
    void removeTransferById(const QString& id);
    void updateTransfersSummary();
    void updateBottomProgressVisibility();
    void updateRowStatus(int row, const QString& status, const QColor& color, const QString& tooltip = QString());
    void updateRowActions(int row, const QString& id, const QString& status);
    QStringList selectedTransferIds() const;
    void updateTransferActionButtons();
    void updateProgressCell(int row, int percent, const QString& text, const QString& status = QString());

    SessionConfig m_config;
    SftpClient* m_client = nullptr;
    QList<SftpFileInfo> m_currentFiles;
    QString m_pendingSymlinkNavigation;

    // Tabs
    QTabWidget* m_tabWidget = nullptr;
    QWidget* m_filesTab = nullptr;
    QWidget* m_transfersTab = nullptr;

    // Files tab elements
    QLineEdit* m_pathEdit = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QToolButton* m_upBtn = nullptr;
    QToolButton* m_homeBtn = nullptr;
    QToolButton* m_refreshBtn = nullptr;
    QToolButton* m_newFolderBtn = nullptr;
    QToolButton* m_uploadBtn = nullptr;
    QToolButton* m_downloadBtn = nullptr;
    SftpFileTableWidget* m_table = nullptr;

    // Transfers tab elements
    QTableWidget* m_transfersTable = nullptr;
    QToolButton* m_pauseResumeBtn = nullptr;
    QToolButton* m_cancelTransfersBtn = nullptr;
    QToolButton* m_retryFailedBtn = nullptr;
    QToolButton* m_clearTransfersBtn = nullptr;
    QSpinBox* m_concurrencySpin = nullptr;
    QList<SftpTransferItem> m_transfers;

    // Bottom generic status elements
    QLabel* m_statusLabel = nullptr;
    QWidget* m_miniProgressWidget = nullptr;
    QProgressBar* m_miniProgressBar = nullptr;
    QLabel* m_miniProgressLabel = nullptr;
    QLabel* m_activityBadge = nullptr;
};

class SftpDockTitleBar : public QWidget {
    Q_OBJECT
public:
    explicit SftpDockTitleBar(QDockWidget* dock, const QString& title, QWidget* parent = nullptr);
    void applyTheme();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    QPointer<QDockWidget> m_dock;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_floatBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;
};

class SftpDockWidget : public QDockWidget {
    Q_OBJECT
public:
    explicit SftpDockWidget(const SessionConfig& config, QWidget* parent = nullptr);

    SftpBrowserWidget* browserWidget() const { return m_browserWidget.data(); }
    const SessionConfig& config() const { return m_config; }
    void applyTheme();

private:
    SessionConfig m_config;
    QPointer<SftpBrowserWidget> m_browserWidget;
};

class SftpBrowserDialog : public QDialog {
    Q_OBJECT
public:
    explicit SftpBrowserDialog(const SessionConfig& config, QWidget* parent = nullptr);
    ~SftpBrowserDialog() override;

    SftpBrowserWidget* browserWidget() const { return m_browserWidget; }
    void navigateTo(const QString& path);
    void onFilesDropped(const QStringList& localPaths);
    void applyTheme();

private:
    SftpBrowserWidget* m_browserWidget = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SFTPBROWSERDIALOG_H
