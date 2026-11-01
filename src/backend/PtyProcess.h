#ifndef NICETERM_PTYPROCESS_H
#define NICETERM_PTYPROCESS_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QProcessEnvironment>

#ifdef Q_OS_WIN
#include <QProcess>
#else
#include <QSocketNotifier>
#endif

namespace NiceTerm {

class PtyProcess : public QObject {
    Q_OBJECT
public:
    explicit PtyProcess(QObject* parent = nullptr);
    ~PtyProcess();

    bool start(const QString& program, const QStringList& arguments, int rows = 24, int cols = 80);
    void write(const QByteArray& data);
    void resize(int rows, int cols);
    void terminate();
    void kill();
    bool isRunning() const;
    qint64 processId() const;

    void setProcessEnvironment(const QProcessEnvironment& environment) {
        m_environment = environment;
    }

    void setWorkingDirectory(const QString& dir) {
        m_workingDirectory = dir;
    }
    QString workingDirectory() const {
        return m_workingDirectory;
    }

signals:
    void readyRead(const QByteArray& data);
    void finished(int exitCode);
    void errorOccurred(const QString& error);

private slots:
#ifndef Q_OS_WIN
    void onSocketReadReady();
#else
    void onWinProcessReadyRead();
    void onWinProcessFinished(int exitCode);
    void onWinProcessError(QProcess::ProcessError error);
#endif

private:
    void cleanup();

    QProcessEnvironment m_environment;
    QString m_workingDirectory;
    int m_rows = 24;
    int m_cols = 80;

#ifndef Q_OS_WIN
    int m_masterFd = -1;
    qint64 m_pid = -1;
    QSocketNotifier* m_readNotifier = nullptr;
#else
    QProcess* m_winProcess = nullptr;
#endif
};

} // namespace NiceTerm

#endif // NICETERM_PTYPROCESS_H

