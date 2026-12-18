#include "TerminalComponent.h"
#include "AuthPromptDialog.h"
#include "../core/TotpGenerator.h"
#include "../core/ConfigManager.h"
#include "../core/AppConfig.h"
#include "../backend/SshBackend.h"
#include "../backend/MockBackend.h"
#ifdef NICETERM_ENABLE_SERIAL
#include "../backend/SerialBackend.h"
#endif
#include "../backend/LocalBackend.h"
#include <QVBoxLayout>
#include <QFileDialog>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QStandardPaths>
#include <QDir>

namespace NiceTerm {

TerminalComponent::TerminalComponent(const SessionConfig& config, QWidget* parent)
    : QWidget(parent), m_config(config)
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_terminalWidget = new TerminalWidget(this);
    m_terminalWidget->applyConfig(m_config);
    m_terminalWidget->setAcceptDrops(true);
    m_terminalWidget->installEventFilter(this);
    layout->addWidget(m_terminalWidget, 1);
    setFocusProxy(m_terminalWidget);

    m_logger = new SessionLogger(this);
    connect(m_logger, &SessionLogger::loggingStarted, this, &TerminalComponent::onLoggingStarted);
    connect(m_logger, &SessionLogger::loggingStopped, this, &TerminalComponent::onLoggingStopped);
    connect(m_logger, &SessionLogger::loggingError, this, &TerminalComponent::loggingError);

    setupBackend();

    connect(m_terminalWidget, &TerminalWidget::sendData, this, &TerminalComponent::onTerminalSendData);
    connect(m_terminalWidget, &TerminalWidget::terminalResized, this, &TerminalComponent::onTerminalResized);
    connect(m_terminalWidget, &TerminalWidget::titleChanged, this, &TerminalComponent::titleChanged);
    connect(m_terminalWidget, &TerminalWidget::currentDirectoryChanged, this, &TerminalComponent::currentDirectoryChanged);
    connect(m_terminalWidget, &TerminalWidget::textCopied, this, &TerminalComponent::textCopied);
    connect(m_terminalWidget, &TerminalWidget::contextMenuRequested, this, &TerminalComponent::contextMenuRequested);

    connect(&AppConfig::instance(), &AppConfig::configChanged, this, [this]() {
        if (m_useGlobalConfig && m_terminalWidget) {
            m_terminalWidget->applyConfig(m_config);
        }
    });

    connect(&ConfigManager::instance(), &ConfigManager::sessionUpdated, this, [this](const SessionConfig& updated) {
        if (m_useGlobalConfig && !m_config.id.isEmpty() && m_config.id == updated.id) {
            m_config = updated;
        }
    });
}

TerminalComponent::~TerminalComponent() {
    disconnect();
    if (m_logger) {
        m_logger->disconnect(this);
        if (m_logger->isLogging()) {
            m_logger->stopLogging();
        }
    }
    if (m_backend && m_backend->isConnected()) {
        m_backend->disconnectSession();
    }
}

void TerminalComponent::setupBackend() {
    if (m_backend) {
        m_backend->disconnect(this);
        if (m_backend->isConnected()) {
            m_backend->disconnectSession();
        }
        m_backend->deleteLater();
        m_backend = nullptr;
    }

    if (m_config.protocol == "Mock") {
        m_backend = new MockBackend(this);
#ifdef NICETERM_ENABLE_SERIAL
    } else if (m_config.protocol == "Serial") {
        m_backend = new SerialBackend(this);
#endif
    } else if (m_config.protocol == "Local") {
        m_backend = new LocalBackend(this);
    } else {
        auto ssh = new SshBackend(this);
        ssh->setUseGlobalConfig(m_useGlobalConfig);
        if (!m_askpassBinary.isEmpty()) {
            ssh->setAskpassBinary(m_askpassBinary);
        }
        m_backend = ssh;
    }

    connect(m_backend, &ITerminalBackend::dataReceived, this, &TerminalComponent::onBackendDataReceived);
    connect(m_backend, &ITerminalBackend::authPromptDetected, this, &TerminalComponent::onAuthPromptDetected);
    connect(m_backend, &ITerminalBackend::connected, this, &TerminalComponent::onBackendConnected);
    connect(m_backend, &ITerminalBackend::disconnected, this, &TerminalComponent::onBackendDisconnected);
    connect(m_backend, &ITerminalBackend::errorOccurred, this, &TerminalComponent::onBackendError);
}

void TerminalComponent::setSessionConfig(const SessionConfig& config) {
    bool protocolChanged = (m_config.protocol != config.protocol);
    m_config = config;
    if (m_terminalWidget) {
        m_terminalWidget->applyConfig(m_config);
    }
    if (protocolChanged) {
        setupBackend();
    }
}

void TerminalComponent::setUseGlobalConfig(bool enabled) {
    m_useGlobalConfig = enabled;
    if (auto ssh = qobject_cast<SshBackend*>(m_backend)) {
        ssh->setUseGlobalConfig(enabled);
    }
}

void TerminalComponent::setAskpassBinary(const QString& path) {
    m_askpassBinary = path;
    if (auto ssh = qobject_cast<SshBackend*>(m_backend)) {
        ssh->setAskpassBinary(path);
    }
}

void TerminalComponent::connectSession() {
    if (!m_backend) {
        setupBackend();
    }
    if (m_terminalWidget && m_backend) {
        int r = m_terminalWidget->terminalRows();
        int c = m_terminalWidget->terminalCols();
        if (r > 0 && c > 0) {
            m_backend->resizePty(r, c);
        }
    }
    if (m_backend) {
        m_backend->connectSession(m_config);
    }
}

void TerminalComponent::disconnectSession() {
    if (m_backend) {
        m_backend->disconnectSession();
    }
}

void TerminalComponent::reconnect() {
    connectSession();
}

bool TerminalComponent::isConnected() const {
    return m_backend && m_backend->isConnected();
}

QString TerminalComponent::statusString() const {
    return m_backend ? m_backend->statusString() : QStringLiteral("Disconnected");
}

void TerminalComponent::sendData(const QByteArray& data) {
    if (m_backend) {
        m_backend->writeData(data);
    }
}

void TerminalComponent::applyTheme() {
    if (m_terminalWidget) {
        m_terminalWidget->applyTheme();
    }
}

void TerminalComponent::toggleLogging() {
    if (isLogging("individual")) {
        stopLogging("individual");
    } else {
        startLoggingWithDialog();
    }
}

void TerminalComponent::startLoggingWithDialog() {
    QString dir = resolveLogDirectory();
    QString pattern = resolveLogPattern();
    QString target = resolveLogTarget();
    QString defaultName = SessionLogger::generateLogFilename(pattern, m_config.name, target);
    QString fullDefault = dir + "/" + defaultName;

    QString chosen = QFileDialog::getSaveFileName(this, "Select Session Log File", fullDefault,
                                                  "Log Files (*.log *.txt);;All Files (*)");
    if (!chosen.isEmpty()) {
        startLogging(chosen, resolveLogMode(), resolveLogAppend(), "individual");
    }
}

bool TerminalComponent::startLogging(const QString& filePath, LogMode mode, bool append, const QString& sinkId) {
    if (!m_logger) return false;
    bool ok = m_logger->startLogging(filePath, mode, append, sinkId);
    emit loggingStateChanged(m_logger->isLogging());
    return ok;
}

void TerminalComponent::stopLogging(const QString& sinkId) {
    if (m_logger) {
        m_logger->stopLogging(sinkId);
        emit loggingStateChanged(m_logger->isLogging());
    }
}

void TerminalComponent::pauseLogging(const QString& sinkId) {
    if (m_logger) {
        m_logger->pauseLogging(sinkId);
    }
}

void TerminalComponent::resumeLogging(const QString& sinkId) {
    if (m_logger) {
        m_logger->resumeLogging(sinkId);
    }
}

bool TerminalComponent::isLogging(const QString& sinkId) const {
    return m_logger ? m_logger->isLogging(sinkId) : false;
}

bool TerminalComponent::isPaused(const QString& sinkId) const {
    return m_logger ? m_logger->isPaused(sinkId) : false;
}

QString TerminalComponent::currentLogFile(const QString& sinkId) const {
    return m_logger ? m_logger->currentFilePath(sinkId) : QString();
}

qint64 TerminalComponent::logBytesWritten(const QString& sinkId) const {
    return m_logger ? m_logger->bytesWritten(sinkId) : 0;
}

QSize TerminalComponent::sizeHint() const {
    return m_terminalWidget ? m_terminalWidget->sizeHint() : QSize(640, 400);
}

QSize TerminalComponent::minimumSizeHint() const {
    return m_terminalWidget ? m_terminalWidget->minimumSizeHint() : QSize(100, 54);
}

bool TerminalComponent::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_terminalWidget) {
        if (event->type() == QEvent::DragEnter) {
            auto de = static_cast<QDragEnterEvent*>(event);
            if (m_config.isRemoteSshOrSftp() && de->mimeData()->hasUrls()) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::DragMove) {
            auto de = static_cast<QDragMoveEvent*>(event);
            if (m_config.isRemoteSshOrSftp() && de->mimeData()->hasUrls()) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto de = static_cast<QDropEvent*>(event);
            if (de->mimeData()->hasUrls()) {
                QStringList localFiles;
                for (const QUrl& url : de->mimeData()->urls()) {
                    if (url.isLocalFile()) {
                        localFiles.append(url.toLocalFile());
                    }
                }
                if (!localFiles.isEmpty()) {
                    de->acceptProposedAction();
                    emit filesDropped(localFiles);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TerminalComponent::onBackendDataReceived(const QByteArray& data) {
    if (!m_hasReceivedOutput && !data.isEmpty()) {
        m_hasReceivedOutput = true;
        emit firstOutputReceived();
    }
    if (m_terminalWidget) {
        m_terminalWidget->appendData(data);
    }
    if (m_logger && m_logger->isLogging()) {
        m_logger->logData(data);
    }
}

void TerminalComponent::onTerminalSendData(const QByteArray& data) {
    if (m_backend) {
        m_backend->writeData(data);
    }
}

void TerminalComponent::onTerminalResized(int rows, int cols) {
    if (m_backend) {
        m_backend->resizePty(rows, cols);
    }
}

void TerminalComponent::onBackendConnected() {
    if (resolveAutoLog() && m_logger && !m_logger->isLogging("individual")) {
        QString dir = resolveLogDirectory();
        QString pattern = resolveLogPattern();
        QString target = resolveLogTarget();
        QString fname = SessionLogger::generateLogFilename(pattern, m_config.name, target);
        QString fullPath = dir + "/" + fname;
        m_logger->startLogging(fullPath, resolveLogMode(), resolveLogAppend(), "individual");
        emit loggingStateChanged(m_logger->isLogging());
    }
    emit connected();
}

void TerminalComponent::onBackendDisconnected(const QString& reason) {
    emit disconnected(reason);
}

void TerminalComponent::onBackendError(const QString& error) {
    emit errorOccurred(error);
}

void TerminalComponent::onLoggingStarted(const QString& filePath) {
    emit loggingStarted(filePath);
    emit loggingStateChanged(m_logger ? m_logger->isLogging() : false);
}

void TerminalComponent::onLoggingStopped() {
    emit loggingStopped();
    emit loggingStateChanged(m_logger ? m_logger->isLogging() : false);
}

QString TerminalComponent::lookupSessionSecret(bool isTwoFactor) const {
    QString secret = isTwoFactor ? m_config.totpSecret : m_config.password;
    if (!secret.isEmpty() || !m_useGlobalConfig) {
        return secret;
    }

    auto& cfgMgr = ConfigManager::instance();
    if (!m_config.id.isEmpty() && cfgMgr.hasSession(m_config.id)) {
        const auto s = cfgMgr.getSession(m_config.id);
        return isTwoFactor ? s.totpSecret : s.password;
    }
    for (const auto& s : cfgMgr.sessions()) {
        if (s.host == m_config.host && (m_config.username.isEmpty() || s.username == m_config.username)) {
            const QString candidate = isTwoFactor ? s.totpSecret : s.password;
            if (!candidate.isEmpty()) {
                return candidate;
            }
        }
    }
    return QString();
}

void TerminalComponent::onAuthPromptDetected(const QString& prompt, bool isTwoFactor) {
    emit authPromptDetected(prompt, isTwoFactor);
    if (!m_handleAuthPrompts || !m_backend) {
        return;
    }

    if (isTwoFactor) {
        QString secret = lookupSessionSecret(true);
        if (!secret.isEmpty() && m_config.autoSubmit2Fa) {
            QString code = TotpGenerator::generateTotp(secret);
            if (!code.isEmpty()) {
                m_backend->writeData(code.toUtf8() + "\r");
                return;
            }
        }

        if (m_config.showGui2FaPrompt) {
            AuthPromptDialog dlg(prompt, true, m_config, this);
            if (dlg.exec() == QDialog::Accepted) {
                QString code = dlg.enteredCode();
                if (!code.isEmpty()) {
                    m_backend->writeData(code.toUtf8() + "\r");
                }
            }
            return;
        }
    } else {
        QString password = lookupSessionSecret(false);
        if (!password.isEmpty()) {
            m_backend->writeData(password.toUtf8() + "\r");
            return;
        }

        if (m_config.showGui2FaPrompt) {
            AuthPromptDialog dlg(prompt, false, m_config, this);
            if (dlg.exec() == QDialog::Accepted) {
                QString entered = dlg.enteredCode();
                if (!entered.isEmpty()) {
                    if (dlg.rememberPassword()) {
                        m_config.password = entered;
                        m_config.authType = "password";
                        if (m_useGlobalConfig) {
                            ConfigManager::instance().load();
                            if (ConfigManager::instance().hasSession(m_config.id)) {
                                ConfigManager::instance().updateSession(m_config);
                                ConfigManager::instance().save();
                            }
                        }
                    }
                    m_backend->writeData(entered.toUtf8() + "\r");
                }
            }
        }
    }
}

QString TerminalComponent::resolveLogDirectory() const {
    if (m_useGlobalConfig) {
        return AppConfig::instance().resolveLogDirectory(m_config.logDirectory);
    }
    if (!m_config.logDirectory.isEmpty()) {
        return m_config.logDirectory;
    }
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return (docs.isEmpty() ? QDir::homePath() : docs) + "/NiceTermLogs";
}

QString TerminalComponent::resolveLogPattern() const {
    if (m_useGlobalConfig) {
        return AppConfig::instance().resolveLogFileNamePattern(m_config.logFileNamePattern);
    }
    return m_config.logFileNamePattern.isEmpty()
        ? QStringLiteral("%Y%m%d_%H%M%S_{session}.log")
        : m_config.logFileNamePattern;
}

LogMode TerminalComponent::resolveLogMode() const {
    QString modeStr = m_useGlobalConfig
        ? AppConfig::instance().resolveLogMode(m_config.logMode)
        : m_config.logMode;
    if (modeStr == "Raw") return LogMode::Raw;
    if (modeStr == "Timestamped") return LogMode::Timestamped;
    return LogMode::Plain;
}

bool TerminalComponent::resolveLogAppend() const {
    return m_useGlobalConfig
        ? AppConfig::instance().resolveLogAppend(m_config.logAppend)
        : m_config.logAppend;
}

bool TerminalComponent::resolveAutoLog() const {
    return m_useGlobalConfig
        ? AppConfig::instance().resolveAutoLog(m_config.autoLog)
        : m_config.autoLog;
}

QString TerminalComponent::resolveLogTarget() const {
    if (m_config.protocol == "Serial") {
        return m_config.portName.isEmpty() ? QStringLiteral("serial") : m_config.portName;
    }
    if (m_config.protocol == "Local") {
        return QStringLiteral("localhost");
    }
    return m_config.host;
}

} // namespace NiceTerm
