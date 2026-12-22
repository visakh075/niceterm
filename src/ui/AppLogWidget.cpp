#include "AppLogWidget.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/AppLogger.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QScrollBar>
#include <QGuiApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QUrl>

namespace NiceTerm {

AppLogWidget::AppLogWidget(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setupUi();
    applyTheme();
    reloadLog();

    QString path = AppLogger::logFilePath();
    if (!path.isEmpty() && QFile::exists(path)) {
        m_watcher = new QFileSystemWatcher(this);
        m_watcher->addPath(path);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString& p) {
            reloadLog();
            if (m_watcher && !m_watcher->files().contains(p) && QFile::exists(p)) {
                m_watcher->addPath(p);
            }
        });
    }

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(1000);
    connect(m_pollTimer, &QTimer::timeout, this, &AppLogWidget::reloadLog);
    m_pollTimer->start();
}

void AppLogWidget::setupUi() {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(8);

    auto headerRow = new QHBoxLayout();
    m_titleLabel = new QLabel("Application & SSH Diagnostics Log", this);
    m_pathLabel = new QLabel(AppLogger::logFilePath(), this);
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    headerRow->addWidget(m_titleLabel);
    headerRow->addSpacing(12);
    headerRow->addWidget(m_pathLabel, 1);
    layout->addLayout(headerRow);

    auto toolbar = new QHBoxLayout();
    toolbar->setSpacing(6);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter logs (e.g. ProxyJump, SshBackend, SftpClient, ERROR)...");
    m_filterEdit->setClearButtonEnabled(true);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &AppLogWidget::onFilterChanged);

    m_autoScrollCheck = new QCheckBox("Auto-scroll", this);
    m_autoScrollCheck->setChecked(true);

    m_refreshBtn = new QPushButton(IconHelper::refreshIcon(), "Refresh", this);
    m_clearBtn = new QPushButton(IconHelper::trashIcon(), "Clear View", this);
    m_copyBtn = new QPushButton(IconHelper::duplicateIcon(), "Copy", this);
    m_openFolderBtn = new QPushButton(IconHelper::folderOpenIcon(), "Log Folder", this);

    connect(m_refreshBtn, &QPushButton::clicked, this, [this]() {
        m_lastSize = -1;
        reloadLog();
    });
    connect(m_clearBtn, &QPushButton::clicked, this, &AppLogWidget::onClearViewClicked);
    connect(m_copyBtn, &QPushButton::clicked, this, &AppLogWidget::onCopyAllClicked);
    connect(m_openFolderBtn, &QPushButton::clicked, this, &AppLogWidget::onOpenFolderClicked);

    toolbar->addWidget(m_filterEdit, 1);
    toolbar->addWidget(m_autoScrollCheck);
    toolbar->addWidget(m_refreshBtn);
    toolbar->addWidget(m_clearBtn);
    toolbar->addWidget(m_copyBtn);
    toolbar->addWidget(m_openFolderBtn);
    layout->addLayout(toolbar);

    m_logView = new QPlainTextEdit(this);
    m_logView->setReadOnly(true);
    m_logView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_logView->setMaximumBlockCount(10000);
    layout->addWidget(m_logView, 1);
}

void AppLogWidget::applyTheme() {
    const auto& c = Theme::colors();
    QFont guiFont = Theme::defaultGuiFont();
    setFont(guiFont);

    QString monoFamily = c.terminalFontFamily.trimmed().isEmpty() ? QString("monospace") : c.terminalFontFamily;
    QFont mono(monoFamily);
    mono.setStyleHint(QFont::Monospace);
    if (c.terminalFontSize > 0) mono.setPointSize(c.terminalFontSize);
    if (m_logView) {
        m_logView->setFont(mono);
        m_logView->setStyleSheet(QString(
            "QPlainTextEdit {"
            "  background-color: %1;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: 5px;"
            "  padding: 6px;"
            "}"
        ).arg(c.bgActive, c.textSecondary, c.borderDefault));
    }

    setStyleSheet(QString("AppLogWidget { background-color: %1; }").arg(c.bgBase));
    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(QString("font-weight: 600; color: %1; background: transparent;").arg(c.textPrimary));
    }
    if (m_pathLabel) {
        m_pathLabel->setStyleSheet(QString("color: %1; background: transparent;").arg(c.textMuted));
    }
}

void AppLogWidget::reloadLog() {
    QString path = AppLogger::logFilePath();
    if (path.isEmpty()) return;

    QFileInfo info(path);
    if (!info.exists()) {
        m_allLines.clear();
        m_logView->clear();
        m_lastSize = -1;
        m_clearOffset = 0;
        return;
    }

    qint64 sz = info.size();
    if (sz == m_lastSize) return;
    if (sz < m_clearOffset) {
        m_clearOffset = 0;
    }
    m_lastSize = sz;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    if (m_clearOffset > 0) {
        f.seek(m_clearOffset);
    }
    QString text = QString::fromUtf8(f.readAll());
    f.close();

    m_allLines = text.split('\n');
    if (!m_allLines.isEmpty() && m_allLines.last().isEmpty()) {
        m_allLines.removeLast();
    }
    renderFilteredLines();
}

void AppLogWidget::renderFilteredLines() {
    QString filter = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
    QStringList shown;
    if (filter.isEmpty()) {
        shown = m_allLines;
    } else {
        for (const QString& line : m_allLines) {
            if (line.contains(filter, Qt::CaseInsensitive)) {
                shown.append(line);
            }
        }
    }

    int prevScroll = m_logView->verticalScrollBar()->value();
    m_logView->setPlainText(shown.join('\n'));
    if (m_autoScrollCheck && m_autoScrollCheck->isChecked()) {
        m_logView->verticalScrollBar()->setValue(m_logView->verticalScrollBar()->maximum());
    } else {
        m_logView->verticalScrollBar()->setValue(prevScroll);
    }
}

void AppLogWidget::onFilterChanged() {
    renderFilteredLines();
}

void AppLogWidget::onClearViewClicked() {
    QString path = AppLogger::logFilePath();
    QFileInfo info(path);
    m_clearOffset = info.exists() ? info.size() : 0;
    m_lastSize = m_clearOffset;
    m_allLines.clear();
    m_logView->clear();
}

void AppLogWidget::onCopyAllClicked() {
    QGuiApplication::clipboard()->setText(m_logView->toPlainText());
}

void AppLogWidget::onOpenFolderClicked() {
    QString path = AppLogger::logFilePath();
    if (!path.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    }
}

} // namespace NiceTerm
