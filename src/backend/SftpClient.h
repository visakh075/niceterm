#ifndef NICETERM_SFTPCLIENT_H
#define NICETERM_SFTPCLIENT_H

#include <QObject>
#include <QString>
#include <QList>
#include <QDateTime>
#include <QProcess>
#include <QTimer>
#include <QElapsedTimer>
#include <QSocketNotifier>
#include <QUuid>
#include <functional>
#include "../core/SessionConfig.h"
#include "../core/EmbeddedKeyMaterializer.h"
#include "../core/ProxyJumpResolver.h"

namespace NiceTerm {

struct SftpFileInfo {
    QString name;
    qint64 size = 0;
    bool isDirectory = false;
    bool isSymlink = false;
    QString target;
    QString permissions;
    QString owner;
    QString group;
    QString modifiedStr;
    QDateTime modifiedTime;

    QString formattedSize() const;
};

struct TransferProgress {
    QString id;
    QString fileName;
    bool isUpload = false;
    qint64 bytesTransferred = 0;
    qint64 totalBytes = 0;
    double speedBytesPerSec = 0.0;
    int percent = 0;
    int etaSeconds = 0;
    int queueIndex = 1;
    int queueTotal = 1;

    QString formattedSpeed() const;
    QString formattedEta() const;
    QString formattedSummary() const;
};

class SftpClient : public QObject {
    Q_OBJECT
public:
    explicit SftpClient(QObject* parent = nullptr);
    ~SftpClient() override;

    void setConfig(const SessionConfig& config);
    const SessionConfig& config() const { return m_config; }

    QString currentDirectory() const { return m_currentDirectory; }
    void setCurrentDirectory(const QString& dir) { m_currentDirectory = dir; }

    bool isBusy() const { return m_isBrowsing || !m_activeWorkers.isEmpty(); }
    bool isBrowsing() const { return m_isBrowsing; }
    bool isPaused() const { return m_isPaused; }
    bool isTransferring() const { return !m_activeWorkers.isEmpty(); }
    int maxConcurrentTransfers() const { return m_maxConcurrentTransfers; }
    void setMaxConcurrentTransfers(int count);

    // Asynchronous SFTP Operations
    void listDirectory(const QString& path = QString());
    QString uploadFile(const QString& localFilePath, const QString& remoteDirectory = QString());
    QString downloadFile(const QString& remoteFilePath, const QString& localDirectory = QString(), qint64 remoteFileSize = -1, bool isDirectory = false);
    void createDirectory(const QString& path);
    void createSymlink(const QString& target, const QString& linkPath);
    void removeFile(const QString& path);
    void removeDirectory(const QString& path);
    void rename(const QString& oldPath, const QString& newPath);
    void changePermissions(const QString& path, const QString& mode);

    // Queue & Pause/Resume Control
    void pauseTransfers();
    void resumeTransfers();
    void retryFailedTransfers();
    void pauseTransfer(const QString& id);
    void resumeTransfer(const QString& id);
    void retryTransfer(const QString& id);
    void cancelTransfer(const QString& id);
    void cancelCurrentOperation();

    // Static Helpers
    static QList<SftpFileInfo> parseLsOutput(const QString& output);
    static bool parseSftpProgressLine(const QString& line, int& outPercent, qint64& outBytes,
                                      double& outSpeedBytesPerSec, int& outEtaSeconds);
    static QString formatBytes(qint64 bytes);
    static QString cleanRemotePath(const QString& basePath, const QString& subPath);
    static QString escapeSftpPath(const QString& path);

signals:
    void directoryListed(const QString& path, const QList<SftpFileInfo>& files);
    void operationStarted(const QString& description);
    void operationProgress(const QString& description, int percentage);
    void operationFinished(const QString& description, bool success, const QString& errorMessage);
    void transferStarted(const QString& id, const QString& fileName, bool isUpload);
    void transferProgress(const TransferProgress& progress);
    void transferFinished(const QString& id, const QString& filePath, bool isUpload, bool success, const QString& errorMessage);
    void transferPaused(const QString& id, const QString& filePath);
    void transferResumed(const QString& id, const QString& filePath);

private slots:
    void onBrowseProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onBrowseProcessReadyRead();
    void onProgressTick();

private:
    struct TransferTask {
        QString id;
        bool isUpload = false;
        bool isDirectory = false;
        QString localPath;
        QString remotePath;
        qint64 totalBytes = 0;
        qint64 initialBytes = 0;
        bool isResume = false;
        QString status = "Queued";
        QString error;
    };

    struct ActiveTransferWorker {
        ~ActiveTransferWorker();
        TransferTask task;
        QProcess* process = nullptr;
        QByteArray stdoutBuffer;
        QByteArray stderrBuffer;
        int ptyMasterFd = -1;
        QSocketNotifier* ptyNotifier = nullptr;
        QByteArray ptyLineBuffer;
        bool hasPtyProgress = false;
        int ptyPercent = 0;
        qint64 ptyBytes = 0;
        double ptySpeedBytesPerSec = 0.0;
        int ptyEtaSeconds = 0;
        qint64 ptyLastUpdateMs = 0;
        QElapsedTimer timer;
        qint64 lastBytesTransferred = 0;
        qint64 lastTimeMs = 0;
        double smoothedSpeed = 0.0;
        bool isPausing = false;
    };

    QProcess* launchSftpBatch(const QStringList& commands, QString& outError, QObject* processParent,
                              int* outPtyMasterFd = nullptr);
    void executeBatchCommands(const QStringList& commands, const QString& opDescription,
                              std::function<void(bool success, const QString& stdoutStr, const QString& stderrStr)> onComplete);
    void queueTransfer(const TransferTask& task);
    void dispatchTransferWorkers();
    void onWorkerFinished(ActiveTransferWorker* worker, int exitCode, QProcess::ExitStatus exitStatus);
    void updateProgressTimerState();
    qint64 getUploadBytesTransferred(ActiveTransferWorker* worker) const;

    SessionConfig m_config;
    QString m_currentDirectory = ".";

    // Browse / metadata pipeline (never blocked by transfers)
    bool m_isBrowsing = false;
    QProcess* m_browseProcess = nullptr;
    QString m_currentOpDescription;
    QByteArray m_browseStdoutBuffer;
    QByteArray m_browseStderrBuffer;
    std::function<void(bool, const QString&, const QString&)> m_onBrowseComplete;

    // Concurrent transfer worker pool
    QList<TransferTask> m_transferQueue;
    QList<TransferTask> m_failedTasks;
    QList<ActiveTransferWorker*> m_activeWorkers;
    int m_maxConcurrentTransfers = 1;
    bool m_isPaused = false;
    int m_totalTasksInBatch = 0;
    int m_completedTasksInBatch = 0;

    QTimer* m_progressTimer = nullptr;
    EmbeddedKeyMaterializer* m_keyMaterializer = nullptr;
    ProxyJumpResolver* m_proxyJumpResolver = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SFTPCLIENT_H
