#include "SftpBrowserDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../core/ConfigManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QGuiApplication>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>
#include <QDesktopServices>

namespace NiceTerm {

namespace {
class SizeTableWidgetItem : public QTableWidgetItem {
public:
    SizeTableWidgetItem(const QString& text, qint64 sortBytes)
        : QTableWidgetItem(text) {
        setData(Qt::UserRole, sortBytes);
    }
    bool operator<(const QTableWidgetItem& other) const override {
        QVariant v1 = data(Qt::UserRole);
        QVariant v2 = other.data(Qt::UserRole);
        if (v1.isValid() && v2.isValid()) {
            return v1.toLongLong() < v2.toLongLong();
        }
        return QTableWidgetItem::operator<(other);
    }
};
} // namespace

// ============================================================================
// SftpFileTableWidget (supports drag-and-drop file uploads)
// ============================================================================

SftpFileTableWidget::SftpFileTableWidget(QWidget* parent) : QTableWidget(parent) {
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DropOnly);
}

void SftpFileTableWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void SftpFileTableWidget::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void SftpFileTableWidget::dropEvent(QDropEvent* event) {
    if (event->mimeData()->hasUrls()) {
        QStringList paths;
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                paths.append(url.toLocalFile());
            }
        }
        if (!paths.isEmpty()) {
            event->acceptProposedAction();
            emit filesDropped(paths);
            return;
        }
    }
    event->ignore();
}

// ============================================================================
// TransferProgressDelegate
// ============================================================================

TransferProgressDelegate::TransferProgressDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

void TransferProgressDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    // Draw standard item view background (selection, hover, alternating row colors)
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();
    QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter);

    int percent = index.data(Qt::UserRole).toInt();
    QString text = index.data(Qt::DisplayRole).toString();
    QString status = index.data(Qt::UserRole + 1).toString();

    // Center vertically with 6px margins, and pad horizontally with 8px margins
    int padX = 8;
    int barHeight = 16;
    int barY = option.rect.y() + (option.rect.height() - barHeight) / 2;
    int barW = option.rect.width() - (padX * 2);
    if (barW < 20) return;

    QRect barRect(option.rect.x() + padX, barY, barW, barHeight);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const auto& c = Theme::colors();
    int radius = 3;

    // Track background & border
    painter->setPen(QColor(c.borderSubtle));
    painter->setBrush(QColor(c.bgElevated));
    painter->drawRoundedRect(barRect, radius, radius);

    // Progress chunk fill
    if (percent > 0) {
        int maxFillW = barRect.width() - 2;
        int fillW = qBound(0, (maxFillW * qBound(0, percent, 100)) / 100, maxFillW);
        if (fillW > 0) {
            QRect fillRect(barRect.x() + 1, barRect.y() + 1, fillW, barHeight - 2);
            QColor chunkColor = QColor(c.accentBlue);
            if (status == "Completed") {
                chunkColor = QColor(c.statusGreen);
            } else if (status == "Failed") {
                chunkColor = QColor(c.statusRed);
            } else if (status == "Paused") {
                chunkColor = QColor(c.statusYellow);
            } else if (status == "Cancelled") {
                chunkColor = QColor(c.statusRedHover);
            }
            painter->setPen(Qt::NoPen);
            painter->setBrush(chunkColor);
            painter->drawRoundedRect(fillRect, qMax(1, radius - 1), qMax(1, radius - 1));
        }
    }

    // Text label inside the progress bar (always centered)
    if (!text.isEmpty()) {
        QColor textColor = Theme::isDarkTheme() ? QColor("#ffffff") : QColor(c.textPrimary);
        painter->setPen(textColor);
        QFont f = option.font;
        f.setPointSize(9);
        f.setWeight(QFont::Medium);
        painter->setFont(f);
        painter->drawText(barRect, Qt::AlignCenter, text);
    }

    painter->restore();
}

QSize TransferProgressDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(qMax(s.height(), 26));
    s.setWidth(qMax(s.width(), 160));
    return s;
}

// ============================================================================
// SftpDockTitleBar
// ============================================================================

SftpDockTitleBar::SftpDockTitleBar(QDockWidget* dock, const QString& title, QWidget* parent)
    : QWidget(parent), m_dock(dock)
{
    setObjectName("sftpDockTitleBar");
    applyTheme();

    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 6, 4);
    layout->setSpacing(6);

    auto iconLabel = new QLabel(this);
    iconLabel->setPixmap(IconHelper::sftpIcon().pixmap(14, 14));
    layout->addWidget(iconLabel);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setToolTip(title);
    layout->addWidget(m_titleLabel, 1);

    // Float / Dock Toggle Button
    m_floatBtn = new QToolButton(this);
    m_floatBtn->setIcon(IconHelper::createIcon(
        R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M15 3h6v6M9 21H3v-6M21 3l-7 7M3 21l7-7"/></svg>)"));
    m_floatBtn->setToolTip("Toggle Floating / Docked");
    m_floatBtn->setFixedSize(20, 20);
    m_floatBtn->setCursor(Qt::PointingHandCursor);
    connect(m_floatBtn, &QToolButton::clicked, this, [this]() {
        if (m_dock) {
            QPointer<QDockWidget> dock = m_dock;
            QTimer::singleShot(0, dock.data(), [dock]() {
                if (dock) {
                    dock->setFloating(!dock->isFloating());
                }
            });
        }
    });
    layout->addWidget(m_floatBtn);

    // Close Button
    m_closeBtn = new QToolButton(this);
    m_closeBtn->setObjectName("dockCloseBtn");
    m_closeBtn->setIcon(IconHelper::closeIcon());
    m_closeBtn->setToolTip("Close SFTP Browser");
    m_closeBtn->setFixedSize(20, 20);
    m_closeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_closeBtn, &QToolButton::clicked, this, [this]() {
        if (m_dock) {
            QPointer<QDockWidget> dock = m_dock;
            QTimer::singleShot(0, dock.data(), [dock]() {
                if (dock) {
                    dock->close();
                }
            });
        }
    });
    layout->addWidget(m_closeBtn);
}

void SftpDockTitleBar::applyTheme() {
    const auto& c = Theme::colors();
    setStyleSheet(QString(
        "QWidget#sftpDockTitleBar { background-color: %1; border-bottom: 1px solid %2; }"
        "QLabel { color: %3; font-size: 11px; font-weight: bold; }"
        "QToolButton { border: none; background: transparent; border-radius: %4; padding: 2px; color: %3; }"
        "QToolButton:hover { background-color: %5; color: %6; }"
        "QToolButton#dockCloseBtn:hover { background-color: %7; color: #ffffff; }"
    ).arg(c.bgHeaderInactive, c.borderHeader, c.textMuted, c.borderRadius, c.bgElevated, c.textPrimary, c.statusRedHover));
}

void SftpDockTitleBar::mousePressEvent(QMouseEvent* event) {
    event->ignore();
}

void SftpDockTitleBar::mouseDoubleClickEvent(QMouseEvent* event) {
    if (m_dock) {
        QPointer<QDockWidget> dock = m_dock;
        QTimer::singleShot(0, dock.data(), [dock]() {
            if (dock) {
                dock->setFloating(!dock->isFloating());
            }
        });
    }
    event->accept();
}

// ============================================================================
// SftpDockWidget
// ============================================================================

SftpDockWidget::SftpDockWidget(const SessionConfig& config, QWidget* parent)
    : QDockWidget(parent), m_config(config)
{
    setObjectName("sftpDock_" + (!config.id.isEmpty() ? config.id : config.host));
    QString title = QString("SFTP — %1 (%2)").arg(config.name.isEmpty() ? config.host : config.name, config.host);
    setWindowTitle(title);
    setAllowedAreas(Qt::AllDockWidgetAreas);
    setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
    setAttribute(Qt::WA_DeleteOnClose, true);

    setTitleBarWidget(new SftpDockTitleBar(this, title, this));

    m_browserWidget = new SftpBrowserWidget(config, this);
    setWidget(m_browserWidget);

    applyTheme();
}

void SftpDockWidget::applyTheme() {
    if (auto tb = qobject_cast<SftpDockTitleBar*>(titleBarWidget())) {
        tb->applyTheme();
    }
    if (m_browserWidget) {
        m_browserWidget->applyTheme();
    }
}

// ============================================================================
// SftpBrowserDialog (Modal / Standalone Dialog Wrapper)
// ============================================================================

SftpBrowserDialog::SftpBrowserDialog(const SessionConfig& config, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QString("SFTP File Browser — %1 (%2)").arg(config.name.isEmpty() ? config.host : config.name, config.host));
    resize(920, 580);
    setMinimumSize(680, 440);
    setAttribute(Qt::WA_DeleteOnClose, false);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(0);

    m_browserWidget = new SftpBrowserWidget(config, this);
    layout->addWidget(m_browserWidget);

    applyTheme();
}

SftpBrowserDialog::~SftpBrowserDialog() = default;

void SftpBrowserDialog::applyTheme() {
    if (m_browserWidget) {
        m_browserWidget->applyTheme();
    }
}

void SftpBrowserDialog::navigateTo(const QString& path) {
    if (m_browserWidget) {
        m_browserWidget->navigateTo(path);
    }
}

void SftpBrowserDialog::onFilesDropped(const QStringList& localPaths) {
    if (m_browserWidget) {
        m_browserWidget->onFilesDropped(localPaths);
    }
}

// ============================================================================
// SftpBrowserWidget
// ============================================================================

SftpBrowserWidget::SftpBrowserWidget(const SessionConfig& config, QWidget* parent)
    : QWidget(parent), m_config(config)
{
    m_client = new SftpClient(this);
    m_client->setConfig(m_config);

    connect(m_client, &SftpClient::directoryListed, this, &SftpBrowserWidget::onDirectoryListed);
    connect(m_client, &SftpClient::operationStarted, this, &SftpBrowserWidget::onOperationStarted);
    connect(m_client, &SftpClient::operationFinished, this, &SftpBrowserWidget::onOperationFinished);
    connect(m_client, &SftpClient::transferStarted, this, &SftpBrowserWidget::onTransferStarted);
    connect(m_client, &SftpClient::transferProgress, this, &SftpBrowserWidget::onTransferProgress);
    connect(m_client, &SftpClient::transferFinished, this, &SftpBrowserWidget::onTransferFinished);
    connect(m_client, &SftpClient::transferPaused, this, &SftpBrowserWidget::onTransferPaused);
    connect(m_client, &SftpClient::transferResumed, this, &SftpBrowserWidget::onTransferResumed);

    setupUi();

    navigateTo(".");
}

SftpBrowserWidget::~SftpBrowserWidget() {
    if (m_client) {
        disconnect(m_client, nullptr, this, nullptr);
        m_client->cancelCurrentOperation();
    }
}

void SftpBrowserWidget::closeEvent(QCloseEvent* event) {
    if (m_client) {
        disconnect(m_client, nullptr, this, nullptr);
        m_client->cancelCurrentOperation();
    }
    QWidget::closeEvent(event);
}

void SftpBrowserWidget::setupUi() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(4);

    m_tabWidget = new QTabWidget(this);
    m_tabWidget->setDocumentMode(true);

    m_filesTab = createFilesTab();
    m_transfersTab = createTransfersTab();

    m_tabWidget->addTab(m_filesTab, IconHelper::folderIcon(), "Files");
    m_tabWidget->addTab(m_transfersTab, IconHelper::createIcon(
        R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="17 1 21 5 17 9"/><path d="M3 11V9a4 4 0 0 1 4-4h14"/><polyline points="7 23 3 19 7 15"/><path d="M21 13v2a4 4 0 0 1-4 4H3"/></svg>)"),
        "Transfers");

    connect(m_tabWidget, &QTabWidget::currentChanged, this, [this](int) {
        updateBottomProgressVisibility();
    });

    mainLayout->addWidget(m_tabWidget, 1);

    auto bottomBar = createBottomStatusBar();
    mainLayout->addWidget(bottomBar, 0);

    applyTheme();
}

QWidget* SftpBrowserWidget::createFilesTab() {
    auto tab = new QWidget(this);
    auto layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 6, 4, 4);
    layout->setSpacing(6);

    auto navLayout = new QHBoxLayout();
    navLayout->setSpacing(4);

    auto makeBtn = [this, navLayout](const QIcon& icon, const QString& tip) -> QToolButton* {
        auto btn = new QToolButton(this);
        btn->setIcon(icon);
        btn->setIconSize(QSize(16, 16));
        btn->setFixedSize(28, 28);
        btn->setToolTip(tip);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        navLayout->addWidget(btn);
        return btn;
    };

    m_upBtn = makeBtn(IconHelper::createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="18 15 12 9 6 15"/></svg>)"), "Go to Parent Directory (..)");
    connect(m_upBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onUpClicked);

    m_homeBtn = makeBtn(IconHelper::createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><polyline points="9 22 9 12 15 12 15 22"/></svg>)"), "Go to Home Directory (~)");
    connect(m_homeBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onHomeClicked);

    m_refreshBtn = makeBtn(IconHelper::refreshIcon(), "Refresh Directory");
    connect(m_refreshBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onRefreshClicked);

    m_pathEdit = new QLineEdit(tab);
    m_pathEdit->setPlaceholderText("Remote path (e.g. /var/www or ~/projects)...");
    m_pathEdit->setClearButtonEnabled(true);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, &SftpBrowserWidget::onPathReturnPressed);
    navLayout->addWidget(m_pathEdit, 1);

    m_newFolderBtn = makeBtn(IconHelper::folderIcon(), "New Folder");
    connect(m_newFolderBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onNewFolderClicked);

    auto symlinkBtn = makeBtn(IconHelper::linkIcon(), "New Symbolic Link");
    connect(symlinkBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onNewSymlinkClicked);

    m_uploadBtn = makeBtn(IconHelper::uploadIcon(), "Upload Local Files...");
    connect(m_uploadBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onUploadClicked);

    m_downloadBtn = makeBtn(IconHelper::downloadIcon(), "Download Selected...");
    connect(m_downloadBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onDownloadClicked);

    layout->addLayout(navLayout);

    auto filterLayout = new QHBoxLayout();
    filterLayout->setContentsMargins(0, 0, 0, 0);

    m_filterEdit = new QLineEdit(tab);
    m_filterEdit->setPlaceholderText("Filter files in current folder...");
    m_filterEdit->setClearButtonEnabled(true);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &SftpBrowserWidget::onFilterTextChanged);
    filterLayout->addWidget(m_filterEdit);

    layout->addLayout(filterLayout);

    m_table = new SftpFileTableWidget(tab);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({"Name", "Size", "Permissions", "Modified"});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(26);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(m_table, &QTableWidget::itemDoubleClicked, this, &SftpBrowserWidget::onItemDoubleClicked);
    connect(m_table, &QTableWidget::customContextMenuRequested, this, &SftpBrowserWidget::onContextMenuRequested);
    connect(m_table, &SftpFileTableWidget::filesDropped, this, &SftpBrowserWidget::onFilesDropped);

    layout->addWidget(m_table, 1);
    return tab;
}

QWidget* SftpBrowserWidget::createTransfersTab() {
    auto tab = new QWidget(this);
    tab->setMinimumWidth(0);
    auto layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 6, 4, 4);
    layout->setSpacing(4);

    // Row 1: Compact Transfers Toolbar + Concurrency control (prevents dock widening)
    auto barLayout = new QHBoxLayout();
    barLayout->setSpacing(4);

    // Pause / Resume Queue Button
    m_pauseResumeBtn = new QToolButton(tab);
    m_pauseResumeBtn->setIcon(IconHelper::createIcon(
        R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="6" y="4" width="4" height="16"/><rect x="14" y="4" width="4" height="16"/></svg>)"));
    m_pauseResumeBtn->setText("Pause");
    m_pauseResumeBtn->setToolTip("Pause / Resume Transfer Queue");
    m_pauseResumeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_pauseResumeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_pauseResumeBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onPauseResumeClicked);
    barLayout->addWidget(m_pauseResumeBtn);

    // Retry Failed Button
    m_retryFailedBtn = new QToolButton(tab);
    m_retryFailedBtn->setIcon(IconHelper::refreshIcon());
    m_retryFailedBtn->setText("Retry");
    m_retryFailedBtn->setToolTip("Retry Failed Transfers");
    m_retryFailedBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_retryFailedBtn->setCursor(Qt::PointingHandCursor);
    connect(m_retryFailedBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onRetryFailedClicked);
    barLayout->addWidget(m_retryFailedBtn);

    // Clear Completed Button
    m_clearTransfersBtn = new QToolButton(tab);
    m_clearTransfersBtn->setIcon(IconHelper::trashIcon());
    m_clearTransfersBtn->setText("Clear");
    m_clearTransfersBtn->setToolTip("Clear Completed / Cancelled Transfers");
    m_clearTransfersBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_clearTransfersBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearTransfersBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onClearTransfersClicked);
    barLayout->addWidget(m_clearTransfersBtn);

    // Cancel Active Button
    m_cancelTransfersBtn = new QToolButton(tab);
    m_cancelTransfersBtn->setIcon(IconHelper::closeIcon());
    m_cancelTransfersBtn->setText("Cancel");
    m_cancelTransfersBtn->setToolTip("Cancel Active Transfers");
    m_cancelTransfersBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_cancelTransfersBtn->setCursor(Qt::PointingHandCursor);
    connect(m_cancelTransfersBtn, &QToolButton::clicked, this, &SftpBrowserWidget::onCancelTransfersClicked);
    barLayout->addWidget(m_cancelTransfersBtn);

    barLayout->addStretch(1);

    auto concLabel = new QLabel("Parallel:", tab);
    concLabel->setStyleSheet("font-size: 11px;");
    barLayout->addWidget(concLabel);

    m_concurrencySpin = new QSpinBox(tab);
    m_concurrencySpin->setRange(1, 8);
    m_concurrencySpin->setValue(m_client ? m_client->maxConcurrentTransfers() : 1);
    m_concurrencySpin->setToolTip("Maximum concurrent file transfers (1-8)");
    m_concurrencySpin->setFixedWidth(48);
    connect(m_concurrencySpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_client) {
            m_client->setMaxConcurrentTransfers(val);
        }
    });
    barLayout->addWidget(m_concurrencySpin);

    layout->addLayout(barLayout);

    // Row 2: Summary label (Ignored horizontal policy so it never widens the dock)
    m_transfersSummaryLabel = new QLabel("No transfers in queue", tab);
    m_transfersSummaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_transfersSummaryLabel);

    // Transfers Table
    m_transfersTable = new QTableWidget(tab);
    m_transfersTable->setMinimumWidth(0);
    m_transfersTable->setColumnCount(8);
    m_transfersTable->setHorizontalHeaderLabels({"File", "Type", "Size", "Progress", "Speed", "ETA", "Status", "Actions"});
    m_transfersTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    m_transfersTable->horizontalHeader()->resizeSection(3, 190);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    m_transfersTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::ResizeToContents);

    m_transfersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_transfersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_transfersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_transfersTable->setShowGrid(false);
    m_transfersTable->setAlternatingRowColors(true);
    m_transfersTable->verticalHeader()->setVisible(false);
    m_transfersTable->verticalHeader()->setDefaultSectionSize(28);
    m_transfersTable->setItemDelegateForColumn(3, new TransferProgressDelegate(m_transfersTable));
    m_transfersTable->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_transfersTable, &QTableWidget::customContextMenuRequested, this, &SftpBrowserWidget::onTransfersContextMenuRequested);

    layout->addWidget(m_transfersTable, 1);
    return tab;
}

QWidget* SftpBrowserWidget::createBottomStatusBar() {
    auto bar = new QWidget(this);
    bar->setObjectName("sftpBottomBar");

    auto layout = new QHBoxLayout(bar);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(10);

    m_statusLabel = new QLabel("", bar);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_statusLabel, 1);

    m_miniProgressWidget = new QWidget(bar);
    auto miniLayout = new QHBoxLayout(m_miniProgressWidget);
    miniLayout->setContentsMargins(0, 0, 0, 0);
    miniLayout->setSpacing(6);

    m_miniProgressBar = new QProgressBar(m_miniProgressWidget);
    m_miniProgressBar->setFixedHeight(14);
    m_miniProgressBar->setMinimumWidth(130);
    m_miniProgressBar->setMaximumWidth(180);
    m_miniProgressBar->setRange(0, 100);
    m_miniProgressBar->setTextVisible(true);
    m_miniProgressBar->setAlignment(Qt::AlignCenter);
    miniLayout->addWidget(m_miniProgressBar);

    m_miniProgressLabel = new QLabel(m_miniProgressWidget);
    m_miniProgressLabel->setStyleSheet("color: #38bdf8; font-size: 11px; font-weight: 500;");
    m_miniProgressLabel->setMaximumWidth(220);
    m_miniProgressLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    miniLayout->addWidget(m_miniProgressLabel);

    m_miniProgressWidget->setVisible(false);
    layout->addWidget(m_miniProgressWidget, 0);

    m_activityBadge = new QLabel("●", bar);
    m_activityBadge->setToolTip("Ready");
    m_activityBadge->setStyleSheet("background: transparent; border: none; color: #4ade80; padding: 0px 4px; font-size: 12px;");
    layout->addWidget(m_activityBadge, 0);

    return bar;
}

void SftpBrowserWidget::navigateTo(const QString& path) {
    if (m_client) {
        m_client->listDirectory(path);
    }
}

void SftpBrowserWidget::onDirectoryListed(const QString& path, const QList<SftpFileInfo>& files) {
    m_pathEdit->setText(path);
    m_currentFiles = files;
    populateTable(files);

    int folderCount = 0;
    int fileCount = 0;
    for (const auto& f : files) {
        if (f.isDirectory) folderCount++;
        else fileCount++;
    }
    m_statusLabel->setText(QString("%1 items (%2 folder%3, %4 file%5)")
        .arg(files.size())
        .arg(folderCount).arg(folderCount == 1 ? "" : "s")
        .arg(fileCount).arg(fileCount == 1 ? "" : "s"));
}

void SftpBrowserWidget::populateTable(const QList<SftpFileInfo>& files) {
    m_table->setRowCount(0);
    m_table->setSortingEnabled(false);

    QString filter = m_filterEdit ? m_filterEdit->text().trimmed().toLower() : QString();

    for (int i = 0; i < files.size(); ++i) {
        const auto& file = files[i];

        if (!filter.isEmpty() && !file.name.toLower().contains(filter)) {
            continue;
        }

        int row = m_table->rowCount();
        m_table->insertRow(row);

        QIcon icon;
        if (file.isSymlink) {
            icon = IconHelper::linkIcon();
        } else if (file.isDirectory) {
            icon = IconHelper::folderIcon();
        } else {
            icon = IconHelper::fileIcon();
        }

        QString displayName = file.name;
        if (file.isSymlink && !file.target.isEmpty()) {
            displayName += QString(" -> %1").arg(file.target);
        }

        auto nameItem = new QTableWidgetItem(icon, displayName);
        nameItem->setData(Qt::UserRole, i);
        m_table->setItem(row, 0, nameItem);

        qint64 sortBytes = file.isDirectory ? -1 : file.size;
        auto sizeItem = new SizeTableWidgetItem(file.formattedSize(), sortBytes);
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(row, 1, sizeItem);

        auto permItem = new QTableWidgetItem(file.permissions);
        permItem->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(row, 2, permItem);

        auto modItem = new QTableWidgetItem(file.modifiedStr);
        modItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_table->setItem(row, 3, modItem);
    }

    m_table->setSortingEnabled(true);
}

SftpFileInfo* SftpBrowserWidget::fileInfoFromRow(int row) {
    if (row < 0 || row >= m_table->rowCount()) return nullptr;
    auto item = m_table->item(row, 0);
    if (!item) return nullptr;
    int idx = item->data(Qt::UserRole).toInt();
    if (idx >= 0 && idx < m_currentFiles.size()) {
        return &m_currentFiles[idx];
    }
    return nullptr;
}

QList<SftpFileInfo> SftpBrowserWidget::selectedFiles() {
    QList<SftpFileInfo> result;
    auto selectedRanges = m_table->selectedRanges();
    QSet<int> rowSet;
    for (const auto& range : selectedRanges) {
        for (int r = range.topRow(); r <= range.bottomRow(); ++r) {
            rowSet.insert(r);
        }
    }

    for (int row : rowSet) {
        auto info = fileInfoFromRow(row);
        if (info) {
            result.append(*info);
        }
    }
    return result;
}

void SftpBrowserWidget::onOperationStarted(const QString& description) {
    if (m_activityBadge) {
        m_activityBadge->setToolTip(description + "...");
        m_activityBadge->setStyleSheet("background: transparent; border: none; color: #facc15; padding: 0px 4px; font-size: 12px;");
    }
}

void SftpBrowserWidget::onOperationFinished(const QString& description, bool success, const QString& errorMessage) {
    if (success) {
        m_pendingSymlinkNavigation.clear();
        if (m_activityBadge) {
            m_activityBadge->setToolTip("Ready");
            m_activityBadge->setStyleSheet("background: transparent; border: none; color: #4ade80; padding: 0px 4px; font-size: 12px;");
        }
    } else {
        if (m_activityBadge) {
            m_activityBadge->setToolTip(QString("Error in %1: %2").arg(description, errorMessage));
            m_activityBadge->setStyleSheet("background: transparent; border: none; color: #f87171; padding: 0px 4px; font-size: 12px;");
        }
        if (!m_pendingSymlinkNavigation.isEmpty() && description == "List Directory" &&
            (errorMessage.contains("not a directory", Qt::CaseInsensitive) ||
             errorMessage.contains("is not a directory", Qt::CaseInsensitive))) {
            QString symlinkName = m_pendingSymlinkNavigation;
            m_pendingSymlinkNavigation.clear();
            m_statusLabel->setText(QString("'%1' is a symlink to a file. Initiating download...").arg(symlinkName));
            QString remotePath = SftpClient::cleanRemotePath(m_client->currentDirectory(), symlinkName);
            QString localDir = QFileDialog::getExistingDirectory(this, "Select Local Download Destination", QDir::homePath());
            if (!localDir.isEmpty()) {
                QString id = m_client->downloadFile(remotePath, localDir, -1, false);
                addTransferRecord(id, symlinkName, remotePath, QDir(localDir).filePath(symlinkName), false, false, -1);
            }
            return;
        }
        m_pendingSymlinkNavigation.clear();

        m_statusLabel->setText(QString("Error in %1: %2").arg(description, errorMessage));

        if (errorMessage.contains("Permission denied", Qt::CaseInsensitive) ||
            errorMessage.contains("keyboard-interactive", Qt::CaseInsensitive) ||
            errorMessage.contains("Authentication failed", Qt::CaseInsensitive)) {

            bool ok = false;
            QString pwd = QInputDialog::getText(this, "SFTP Authentication Required",
                QString("Permission denied connecting to %1@%2.\nPlease enter your password or key passphrase:")
                    .arg(m_config.username.isEmpty() ? "user" : m_config.username, m_config.host),
                QLineEdit::Password, "", &ok);

            if (ok && !pwd.isEmpty()) {
                m_config.password = pwd;
                m_config.authType = "password";
                m_client->setConfig(m_config);

                auto& cfgMgr = ConfigManager::instance();
                if (!m_config.id.isEmpty() && cfgMgr.hasSession(m_config.id)) {
                    auto s = cfgMgr.getSession(m_config.id);
                    s.password = pwd;
                    s.authType = "password";
                    cfgMgr.updateSession(s);
                    cfgMgr.save();
                } else {
                    for (auto s : cfgMgr.sessions()) {
                        if (s.host == m_config.host && (m_config.username.isEmpty() || s.username == m_config.username)) {
                            s.password = pwd;
                            s.authType = "password";
                            cfgMgr.updateSession(s);
                            cfgMgr.save();
                            break;
                        }
                    }
                }

                m_statusLabel->setText("Retrying with provided password...");
                if (description == "List Directory") {
                    navigateTo(m_client->currentDirectory().isEmpty() ? "." : m_client->currentDirectory());
                }
                return;
            }
        }

        QMessageBox::warning(this, "SFTP Operation Error",
                             QString("Operation failed: %1\n\n%2").arg(description, errorMessage));
    }
}

// ============================================================================
// Transfer Management & Queue Control
// ============================================================================

int SftpBrowserWidget::findRowByTransferId(const QString& id) const {
    if (id.isEmpty()) return -1;
    for (int r = 0; r < m_transfersTable->rowCount(); ++r) {
        auto item = m_transfersTable->item(r, 0);
        if (item && item->data(Qt::UserRole).toString() == id) {
            return r;
        }
    }
    return -1;
}

SftpTransferItem* SftpBrowserWidget::findTransferById(const QString& id) {
    for (auto& item : m_transfers) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

void SftpBrowserWidget::removeTransferById(const QString& id) {
    for (int i = 0; i < m_transfers.size(); ++i) {
        if (m_transfers[i].id == id) {
            m_transfers.removeAt(i);
            break;
        }
    }
}

void SftpBrowserWidget::updateRowStatus(int row, const QString& status, const QColor& color, const QString& tooltip) {
    if (row < 0 || row >= m_transfersTable->rowCount()) return;
    auto item = m_transfersTable->item(row, 6);
    if (!item) {
        item = new QTableWidgetItem(status);
        item->setTextAlignment(Qt::AlignCenter);
        m_transfersTable->setItem(row, 6, item);
    } else {
        item->setText(status);
    }
    item->setTextAlignment(Qt::AlignCenter);
    item->setForeground(color);
    if (!tooltip.isEmpty()) {
        item->setToolTip(tooltip);
    }
}

void SftpBrowserWidget::updateProgressCell(int row, int percent, const QString& text, const QString& status) {
    if (row < 0 || row >= m_transfersTable->rowCount()) return;
    auto item = m_transfersTable->item(row, 3);
    if (!item) {
        item = new QTableWidgetItem();
        item->setTextAlignment(Qt::AlignCenter);
        m_transfersTable->setItem(row, 3, item);
    }
    if (percent >= 0) {
        item->setData(Qt::UserRole, percent);
    }
    if (!text.isEmpty()) {
        item->setData(Qt::DisplayRole, text);
    }
    if (!status.isEmpty()) {
        item->setData(Qt::UserRole + 1, status);
    }
}

void SftpBrowserWidget::applyTheme() {
    const auto& c = Theme::colors();

    // Bottom Bar
    if (auto bottomBar = findChild<QWidget*>("sftpBottomBar")) {
        bottomBar->setStyleSheet(QString(
            "QWidget#sftpBottomBar { border-top: 1px solid %1; background-color: %2; }"
            "QLabel { color: %3; font-size: 11px; }"
        ).arg(c.borderDefault, c.bgBase, c.textMuted));
    }

    // Mini Progress Bar
    if (m_miniProgressBar) {
        m_miniProgressBar->setStyleSheet(QString(
            "QProgressBar { border: 1px solid %1; border-radius: %2; text-align: center; background-color: %3; font-size: 10px; color: %4; font-weight: 500; }"
            "QProgressBar::chunk { background-color: %5; border-radius: 2px; }"
        ).arg(c.borderSubtle, c.borderRadius, c.bgElevated, c.textPrimary, c.accentBlue));
    }

    if (m_miniProgressLabel) {
        m_miniProgressLabel->setStyleSheet(QString("color: %1; font-size: 11px; font-weight: 500;").arg(c.accentBlueLight));
    }

    // Transfers Action Buttons
    QString actionBtnStyle = QString(
        "QToolButton { padding: 4px 10px; border: 1px solid %1; border-radius: %2; background-color: %3; color: %4; font-size: 11px; font-weight: 500; }"
        "QToolButton:hover { background-color: %5; border-color: %6; color: %7; }"
        "QToolButton:pressed { background-color: %8; }"
    ).arg(c.borderSubtle, c.borderRadius, c.bgElevated, c.textSecondary, c.borderSubtle, c.borderActive, c.textPrimary, c.bgBase);

    if (m_pauseResumeBtn) m_pauseResumeBtn->setStyleSheet(actionBtnStyle);
    if (m_retryFailedBtn) m_retryFailedBtn->setStyleSheet(actionBtnStyle);
    if (m_clearTransfersBtn) m_clearTransfersBtn->setStyleSheet(actionBtnStyle);
    if (m_cancelTransfersBtn) m_cancelTransfersBtn->setStyleSheet(actionBtnStyle);

    if (m_transfersSummaryLabel) {
        m_transfersSummaryLabel->setStyleSheet(QString("color: %1; font-size: 11px;").arg(c.textMuted));
    }

    // Redraw table viewports so the custom delegate and table stylesheet use current theme
    if (m_transfersTable) {
        m_transfersTable->viewport()->update();
    }
    if (m_table) {
        m_table->viewport()->update();
    }
}

void SftpBrowserWidget::addTransferRecord(const QString& id, const QString& fileName, const QString& filePath,
                                         const QString& localPath, bool isUpload, bool isDirectory, qint64 totalBytes) {
    SftpTransferItem record;
    record.id = id;
    record.fileName = fileName;
    record.filePath = filePath;
    record.localPath = localPath;
    record.isUpload = isUpload;
    record.isDirectory = isDirectory;
    record.totalBytes = totalBytes;
    record.status = "Queued";

    int row = m_transfersTable->rowCount();
    m_transfersTable->insertRow(row);

    // Col 0: File
    QIcon icon;
    if (isDirectory) {
        icon = IconHelper::folderIcon();
    } else if (isUpload) {
        icon = IconHelper::uploadIcon();
    } else {
        icon = IconHelper::downloadIcon();
    }
    auto nameItem = new QTableWidgetItem(icon, fileName);
    nameItem->setData(Qt::UserRole, id); // Store UUID
    nameItem->setToolTip(filePath);
    nameItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_transfersTable->setItem(row, 0, nameItem);

    // Col 1: Type
    const auto& c = Theme::colors();
    QString typeStr = isUpload ? "Upload" : "Download";
    if (isDirectory) typeStr += " (Dir)";
    auto typeItem = new QTableWidgetItem(typeStr);
    typeItem->setTextAlignment(Qt::AlignCenter);
    typeItem->setForeground(isUpload ? QColor(c.accentBlueLight) : QColor(c.statusGreen));
    m_transfersTable->setItem(row, 1, typeItem);

    // Col 2: Size
    QString sizeStr = isDirectory ? "Directory" : (totalBytes > 0 ? SftpClient::formatBytes(totalBytes) : "-");
    auto sizeItem = new QTableWidgetItem(sizeStr);
    sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_transfersTable->setItem(row, 2, sizeItem);

    // Col 3: Progress
    auto pItem = new QTableWidgetItem();
    pItem->setTextAlignment(Qt::AlignCenter);
    pItem->setData(Qt::UserRole, 0);
    pItem->setData(Qt::DisplayRole, "Queued");
    pItem->setData(Qt::UserRole + 1, "Queued");
    m_transfersTable->setItem(row, 3, pItem);

    // Col 4: Speed
    auto speedItem = new QTableWidgetItem("-");
    speedItem->setTextAlignment(Qt::AlignCenter);
    m_transfersTable->setItem(row, 4, speedItem);

    // Col 5: ETA
    auto etaItem = new QTableWidgetItem("-");
    etaItem->setTextAlignment(Qt::AlignCenter);
    m_transfersTable->setItem(row, 5, etaItem);

    // Col 6: Status
    auto statusItem = new QTableWidgetItem("Queued");
    statusItem->setTextAlignment(Qt::AlignCenter);
    statusItem->setForeground(QColor(c.textMuted));
    m_transfersTable->setItem(row, 6, statusItem);

    // Col 7: Per-entry Actions
    m_transfers.append(record);
    updateRowActions(row, id, "Queued");
    updateTransfersSummary();
}

void SftpBrowserWidget::updateRowActions(int row, const QString& id, const QString& status) {
    if (!m_transfersTable || row < 0 || row >= m_transfersTable->rowCount()) return;

    auto container = new QWidget(m_transfersTable);
    auto layout = new QHBoxLayout(container);
    layout->setContentsMargins(2, 1, 2, 1);
    layout->setSpacing(4);

    auto makeBtn = [container](const QIcon& icon, const QString& tooltip) -> QToolButton* {
        auto btn = new QToolButton(container);
        btn->setIcon(icon);
        btn->setIconSize(QSize(13, 13));
        btn->setFixedSize(22, 22);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(tooltip);
        return btn;
    };

    if (status == "Transferring" || status == "Queued") {
        auto pauseBtn = makeBtn(IconHelper::createIcon(
            R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="6" y="4" width="4" height="16"/><rect x="14" y="4" width="4" height="16"/></svg>)"),
            "Pause");
        connect(pauseBtn, &QToolButton::clicked, this, [this, id]() {
            if (m_client) m_client->pauseTransfer(id);
        });
        layout->addWidget(pauseBtn);

        auto cancelBtn = makeBtn(IconHelper::closeIcon(), "Cancel");
        connect(cancelBtn, &QToolButton::clicked, this, [this, id]() {
            if (m_client) m_client->cancelTransfer(id);
        });
        layout->addWidget(cancelBtn);
    } else if (status == "Paused") {
        auto resumeBtn = makeBtn(IconHelper::createIcon(
            R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="5 3 19 12 5 21 5 3"/></svg>)"),
            "Resume");
        connect(resumeBtn, &QToolButton::clicked, this, [this, id]() {
            if (m_client) m_client->resumeTransfer(id);
        });
        layout->addWidget(resumeBtn);

        auto cancelBtn = makeBtn(IconHelper::closeIcon(), "Cancel");
        connect(cancelBtn, &QToolButton::clicked, this, [this, id]() {
            if (m_client) m_client->cancelTransfer(id);
        });
        layout->addWidget(cancelBtn);
    } else if (status == "Failed") {
        auto retryBtn = makeBtn(IconHelper::refreshIcon(), "Retry");
        connect(retryBtn, &QToolButton::clicked, this, [this, id]() {
            if (!m_client) return;
            auto t = findTransferById(id);
            if (t) {
                t->status = "Queued";
                t->error.clear();
            }
            int r = findRowByTransferId(id);
            if (r >= 0) {
                updateProgressCell(r, 0, "Queued", "Queued");
                updateRowStatus(r, "Queued", QColor(Theme::colors().textMuted));
                updateRowActions(r, id, "Queued");
            }
            m_client->retryTransfer(id);
            updateTransfersSummary();
        });
        layout->addWidget(retryBtn);

        auto removeBtn = makeBtn(IconHelper::trashIcon(), "Remove");
        connect(removeBtn, &QToolButton::clicked, this, [this, id]() {
            int r = findRowByTransferId(id);
            if (r >= 0) m_transfersTable->removeRow(r);
            removeTransferById(id);
            updateTransfersSummary();
        });
        layout->addWidget(removeBtn);
    } else {
        auto removeBtn = makeBtn(IconHelper::trashIcon(), "Remove");
        connect(removeBtn, &QToolButton::clicked, this, [this, id]() {
            int r = findRowByTransferId(id);
            if (r >= 0) m_transfersTable->removeRow(r);
            removeTransferById(id);
            updateTransfersSummary();
        });
        layout->addWidget(removeBtn);
    }

    m_transfersTable->setCellWidget(row, 7, container);
}

void SftpBrowserWidget::updateTransfersSummary() {
    int activeCount = 0;
    int completedCount = 0;
    int queuedCount = 0;
    int pausedCount = 0;
    int failedCount = 0;

    for (const auto& item : m_transfers) {
        if (item.status == "Transferring" || item.status == "In Progress") activeCount++;
        else if (item.status == "Completed") completedCount++;
        else if (item.status == "Queued") queuedCount++;
        else if (item.status == "Paused") pausedCount++;
        else if (item.status == "Failed") failedCount++;
    }

    if (activeCount > 0) {
        m_tabWidget->setTabText(1, QString("Transfers (%1)").arg(activeCount));
    } else if (pausedCount > 0) {
        m_tabWidget->setTabText(1, QString("Transfers (Paused)"));
    } else {
        m_tabWidget->setTabText(1, "Transfers");
    }

    m_transfersSummaryLabel->setText(
        QString("Total: %1 | Active: %2 | Queued: %3 | Paused: %4 | Failed: %5 | Completed: %6")
            .arg(m_transfers.size())
            .arg(activeCount)
            .arg(queuedCount)
            .arg(pausedCount)
            .arg(failedCount)
            .arg(completedCount));
}

void SftpBrowserWidget::onTransferStarted(const QString& id, const QString& fileName, bool isUpload) {
    Q_UNUSED(fileName);
    Q_UNUSED(isUpload);
    auto t = findTransferById(id);
    if (t) {
        t->status = "Transferring";
    }

    int row = findRowByTransferId(id);
    if (row >= 0) {
        const auto& c = Theme::colors();
        updateRowStatus(row, "Transferring", QColor(c.accentBlue));
        updateProgressCell(row, 0, "Starting...", "Transferring");
        updateRowActions(row, id, "Transferring");
    }
    updateTransfersSummary();
}

void SftpBrowserWidget::onTransferProgress(const TransferProgress& progress) {
    auto t = findTransferById(progress.id);
    if (t) {
        t->status = "Transferring";
        t->bytesTransferred = progress.bytesTransferred;
        t->totalBytes = progress.totalBytes;
    }

    int row = findRowByTransferId(progress.id);
    if (row >= 0) {
        QString pText = progress.totalBytes > 0
            ? QString("%1 / %2 (%3%)").arg(SftpClient::formatBytes(progress.bytesTransferred),
                                          SftpClient::formatBytes(progress.totalBytes)).arg(progress.percent)
            : SftpClient::formatBytes(progress.bytesTransferred);
        updateProgressCell(row, progress.percent, pText, "Transferring");

        if (auto item = m_transfersTable->item(row, 4)) {
            item->setText(progress.formattedSpeed());
        }
        if (auto item = m_transfersTable->item(row, 5)) {
            item->setText(progress.formattedEta());
        }
        const auto& c = Theme::colors();
        updateRowStatus(row, "Transferring", QColor(c.accentBlue));
    }

    updateTransfersSummary();

    // Update Bottom Mini Status (hidden when already viewing the Transfers tab)
    updateBottomProgressVisibility();
    m_miniProgressBar->setValue(progress.percent);
    QString miniText = progress.totalBytes > 0
        ? QString("%1% (%2)").arg(progress.percent).arg(progress.formattedSpeed())
        : progress.formattedSpeed();
    m_miniProgressBar->setFormat(miniText);
    QString shortName = m_miniProgressLabel->fontMetrics().elidedText(progress.fileName, Qt::ElideMiddle, 110);
    m_miniProgressLabel->setText(QString("%1 · %2 · %3")
        .arg(shortName, progress.formattedSpeed(), progress.formattedEta()));
    m_miniProgressLabel->setToolTip(QString("%1: %2 (%3) — ETA: %4")
        .arg(progress.fileName, progress.formattedSpeed(), QString::number(progress.percent) + "%", progress.formattedEta()));
}

void SftpBrowserWidget::onTransferFinished(const QString& id, const QString& filePath, bool isUpload,
                                          bool success, const QString& errorMessage) {
    auto t = findTransferById(id);
    if (t) {
        t->status = success ? "Completed" : (errorMessage == "Cancelled" ? "Cancelled" : "Failed");
        t->error = errorMessage;
    }

    int row = findRowByTransferId(id);
    if (row >= 0) {
        const auto& c = Theme::colors();
        if (success) {
            updateProgressCell(row, 100, "100% Completed", "Completed");
            updateRowStatus(row, "Completed", QColor(c.statusGreen));
        } else if (errorMessage == "Cancelled") {
            int curVal = m_transfersTable->item(row, 3) ? m_transfersTable->item(row, 3)->data(Qt::UserRole).toInt() : 0;
            updateProgressCell(row, curVal, "Cancelled", "Cancelled");
            updateRowStatus(row, "Cancelled", QColor(c.statusYellow));
        } else {
            int curVal = m_transfersTable->item(row, 3) ? m_transfersTable->item(row, 3)->data(Qt::UserRole).toInt() : 0;
            updateProgressCell(row, curVal, "Failed", "Failed");
            updateRowStatus(row, "Failed", QColor(c.statusRed), errorMessage);
        }

        if (auto item = m_transfersTable->item(row, 4)) item->setText("-");
        if (auto item = m_transfersTable->item(row, 5)) item->setText(success ? "Done" : "-");
        updateRowActions(row, id, t ? t->status : (success ? "Completed" : "Failed"));
    }

    updateTransfersSummary();
    updateBottomProgressVisibility();

    QString name = QFileInfo(filePath).fileName();
    if (success) {
        m_statusLabel->setText(QString("%1 completed: %2").arg(isUpload ? "Upload" : "Download", name));
        if (isUpload) {
            onRefreshClicked();
        }
    } else {
        m_statusLabel->setText(QString("%1 failed: %2 (%3)").arg(isUpload ? "Upload" : "Download", name, errorMessage));
    }
}

void SftpBrowserWidget::onTransferPaused(const QString& id, const QString& filePath) {
    Q_UNUSED(filePath);
    auto t = findTransferById(id);
    if (t) {
        t->status = "Paused";
    }

    int row = findRowByTransferId(id);
    if (row >= 0) {
        int curVal = m_transfersTable->item(row, 3) ? m_transfersTable->item(row, 3)->data(Qt::UserRole).toInt() : 0;
        updateProgressCell(row, curVal, "Paused", "Paused");
        if (auto item = m_transfersTable->item(row, 4)) item->setText("-");
        if (auto item = m_transfersTable->item(row, 5)) item->setText("-");
        const auto& c = Theme::colors();
        updateRowStatus(row, "Paused", QColor(c.statusYellow));
        updateRowActions(row, id, "Paused");
    }

    updateTransfersSummary();
}

void SftpBrowserWidget::onTransferResumed(const QString& id, const QString& filePath) {
    Q_UNUSED(filePath);
    auto t = findTransferById(id);
    if (t) {
        t->status = "Queued";
    }

    int row = findRowByTransferId(id);
    if (row >= 0) {
        updateProgressCell(row, 0, "Queued", "Queued");
        const auto& c = Theme::colors();
        updateRowStatus(row, "Queued", QColor(c.textMuted));
        updateRowActions(row, id, "Queued");
    }

    updateTransfersSummary();
}

void SftpBrowserWidget::onPauseResumeClicked() {
    if (!m_client) return;

    if (m_client->isPaused()) {
        m_client->resumeTransfers();
        m_pauseResumeBtn->setText("Pause");
        m_pauseResumeBtn->setIcon(IconHelper::createIcon(
            R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="6" y="4" width="4" height="16"/><rect x="14" y="4" width="4" height="16"/></svg>)"));
        m_statusLabel->setText("Transfer queue resumed.");
    } else {
        m_client->pauseTransfers();
        m_pauseResumeBtn->setText("Resume");
        m_pauseResumeBtn->setIcon(IconHelper::createIcon(
            R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="5 3 19 12 5 21 5 3"/></svg>)"));
        m_statusLabel->setText("Transfer queue paused.");
    }
    updateBottomProgressVisibility();
}

void SftpBrowserWidget::updateBottomProgressVisibility() {
    if (!m_miniProgressWidget) return;
    bool onTransfersTab = (m_tabWidget && m_tabWidget->currentWidget() == m_transfersTab);
    if (onTransfersTab) {
        m_miniProgressWidget->setVisible(false);
        return;
    }
    bool hasActive = false;
    for (const auto& item : m_transfers) {
        if (item.status == "Transferring" || item.status == "Queued" || item.status == "Paused") {
            hasActive = true;
            break;
        }
    }
    m_miniProgressWidget->setVisible(hasActive);
}

void SftpBrowserWidget::onRetryFailedClicked() {
    if (!m_client) return;

    const auto& c = Theme::colors();
    for (auto& t : m_transfers) {
        if (t.status == "Failed") {
            t.status = "Queued";
            t.error.clear();
            int row = findRowByTransferId(t.id);
            if (row >= 0) {
                updateProgressCell(row, 0, "Queued", "Queued");
                updateRowStatus(row, "Queued", QColor(c.textMuted));
            }
        }
    }

    m_client->retryFailedTransfers();
    updateTransfersSummary();
    m_statusLabel->setText("Retrying failed transfers...");
}

void SftpBrowserWidget::onClearTransfersClicked() {
    for (int r = m_transfersTable->rowCount() - 1; r >= 0; --r) {
        auto item = m_transfersTable->item(r, 0);
        if (!item) continue;
        QString id = item->data(Qt::UserRole).toString();
        auto t = findTransferById(id);
        if (t && (t->status == "Completed" || t->status == "Cancelled")) {
            m_transfersTable->removeRow(r);
            removeTransferById(id);
        }
    }

    updateTransfersSummary();
}

void SftpBrowserWidget::onCancelTransfersClicked() {
    if (m_client) {
        m_client->cancelCurrentOperation();
    }

    const auto& c = Theme::colors();
    for (auto& item : m_transfers) {
        if (item.status == "Transferring" || item.status == "Queued" || item.status == "Paused") {
            item.status = "Cancelled";
            int row = findRowByTransferId(item.id);
            if (row >= 0) {
                int curVal = m_transfersTable->item(row, 3) ? m_transfersTable->item(row, 3)->data(Qt::UserRole).toInt() : 0;
                updateProgressCell(row, curVal, "Cancelled", "Cancelled");
                updateRowStatus(row, "Cancelled", QColor(c.statusYellow));
                if (auto speed = m_transfersTable->item(row, 4)) speed->setText("-");
                if (auto eta = m_transfersTable->item(row, 5)) eta->setText("-");
            }
        }
    }

    m_miniProgressWidget->setVisible(false);
    updateTransfersSummary();
    m_statusLabel->setText("Transfers cancelled.");
}

void SftpBrowserWidget::onTransfersContextMenuRequested(const QPoint& pos) {
    auto item = m_transfersTable->itemAt(pos);
    if (!item) return;
    int row = item->row();
    auto nameItem = m_transfersTable->item(row, 0);
    if (!nameItem) return;

    QString id = nameItem->data(Qt::UserRole).toString();
    auto t = findTransferById(id);
    if (!t) return;

    QMenu menu(this);
    if (t->status == "Transferring" || t->status == "Queued") {
        menu.addAction("Pause This Transfer", this, [this, id]() {
            if (m_client) m_client->pauseTransfer(id);
        });
    } else if (t->status == "Paused") {
        menu.addAction("Resume This Transfer", this, [this, id]() {
            if (m_client) m_client->resumeTransfer(id);
        });
    }
    if (t->status == "Transferring" || t->status == "Queued" || t->status == "Paused") {
        menu.addAction("Cancel This Transfer", this, [this, id]() {
            if (m_client) m_client->cancelTransfer(id);
        });
    }

    if (t->status == "Failed") {
        menu.addAction("Retry This Transfer", this, [this, id, t]() {
            t->status = "Queued";
            t->error.clear();
            int r = findRowByTransferId(id);
            if (r >= 0) {
                updateProgressCell(r, 0, "Queued", "Queued");
                updateRowStatus(r, "Queued", QColor(Theme::colors().textMuted));
                updateRowActions(r, id, "Queued");
            }
            if (m_client) m_client->retryTransfer(id);
            updateTransfersSummary();
        });
    }

    if (t->status == "Completed" || t->status == "Cancelled" || t->status == "Failed") {
        menu.addAction("Remove from List", this, [this, id, row]() {
            m_transfersTable->removeRow(row);
            removeTransferById(id);
            updateTransfersSummary();
        });
    }

    menu.addSeparator();
    menu.addAction("Open Local Destination Folder", this, [t]() {
        QString dir;
        if (!t->localPath.isEmpty()) {
            dir = QFileInfo(t->localPath).isDir() ? t->localPath : QFileInfo(t->localPath).path();
        } else {
            dir = QDir::homePath();
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });

    menu.exec(m_transfersTable->viewport()->mapToGlobal(pos));
}

// ============================================================================
// File Browsing Actions & Selection Handling
// ============================================================================

void SftpBrowserWidget::onPathReturnPressed() {
    QString target = m_pathEdit->text().trimmed();
    if (!target.isEmpty()) {
        navigateTo(target);
    }
}

void SftpBrowserWidget::onUpClicked() {
    QString current = m_client->currentDirectory();
    QString parent = SftpClient::cleanRemotePath(current, "..");
    navigateTo(parent);
}

void SftpBrowserWidget::onHomeClicked() {
    navigateTo("~");
}

void SftpBrowserWidget::onRefreshClicked() {
    navigateTo(m_client->currentDirectory());
}

void SftpBrowserWidget::onNewFolderClicked() {
    bool ok = false;
    QString folderName = QInputDialog::getText(this, "Create Remote Directory",
                                              "New Folder Name:", QLineEdit::Normal, "", &ok);
    if (ok && !folderName.trimmed().isEmpty()) {
        QString fullPath = SftpClient::cleanRemotePath(m_client->currentDirectory(), folderName.trimmed());
        m_client->createDirectory(fullPath);
    }
}

void SftpBrowserWidget::onUploadClicked() {
    QStringList localFiles = QFileDialog::getOpenFileNames(this, "Select Local Files to Upload");
    if (localFiles.isEmpty()) return;

    for (const QString& file : localFiles) {
        QFileInfo fi(file);
        QString id = m_client->uploadFile(file, m_client->currentDirectory());
        if (!id.isEmpty()) {
            addTransferRecord(id, fi.fileName(), file, file, true, false, fi.size());
        }
    }
}

void SftpBrowserWidget::onDownloadClicked() {
    auto selected = selectedFiles();
    if (selected.isEmpty()) {
        QMessageBox::information(this, "Download", "Please select one or more files or folders to download.");
        return;
    }

    QString localDest = QFileDialog::getExistingDirectory(this, "Select Local Download Destination", QDir::homePath());
    if (localDest.isEmpty()) return;

    for (const auto& item : selected) {
        QString remotePath = SftpClient::cleanRemotePath(m_client->currentDirectory(), item.name);
        bool isDir = item.isDirectory || item.isSymlink;
        QString id = m_client->downloadFile(remotePath, localDest, item.size, isDir);
        if (!id.isEmpty()) {
            QString targetPath = QDir(localDest).filePath(item.name);
            addTransferRecord(id, item.name, remotePath, targetPath, false, isDir, item.size);
        }
    }
}

void SftpBrowserWidget::onDeleteClicked() {
    auto selected = selectedFiles();
    if (selected.isEmpty()) return;

    auto btn = QMessageBox::question(this, "Confirm Deletion",
                                     QString("Are you sure you want to permanently delete %1 selected item(s) from the remote server?")
                                     .arg(selected.size()),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (btn != QMessageBox::Yes) return;

    for (const auto& item : selected) {
        QString remotePath = SftpClient::cleanRemotePath(m_client->currentDirectory(), item.name);
        if (item.isDirectory) {
            m_client->removeDirectory(remotePath);
        } else {
            m_client->removeFile(remotePath);
        }
    }
}

void SftpBrowserWidget::onRenameClicked() {
    auto selected = selectedFiles();
    if (selected.size() != 1) {
        QMessageBox::information(this, "Rename", "Please select a single item to rename.");
        return;
    }

    const auto& item = selected.first();
    bool ok = false;
    QString newName = QInputDialog::getText(this, "Rename Remote Item",
                                           QString("New name for '%1':").arg(item.name),
                                           QLineEdit::Normal, item.name, &ok);
    if (ok && !newName.trimmed().isEmpty() && newName.trimmed() != item.name) {
        QString oldPath = SftpClient::cleanRemotePath(m_client->currentDirectory(), item.name);
        QString newPath = SftpClient::cleanRemotePath(m_client->currentDirectory(), newName.trimmed());
        m_client->rename(oldPath, newPath);
    }
}

void SftpBrowserWidget::onChmodClicked() {
    auto selected = selectedFiles();
    if (selected.isEmpty()) return;

    bool ok = false;
    QString mode = QInputDialog::getText(this, "Change File Permissions (chmod)",
                                        "Enter Octal Mode (e.g. 755 or 644):",
                                        QLineEdit::Normal, "755", &ok);
    if (ok && !mode.trimmed().isEmpty()) {
        for (const auto& item : selected) {
            QString remotePath = SftpClient::cleanRemotePath(m_client->currentDirectory(), item.name);
            m_client->changePermissions(remotePath, mode.trimmed());
        }
    }
}

void SftpBrowserWidget::onCopyPathClicked() {
    auto selected = selectedFiles();
    if (selected.isEmpty()) return;

    QStringList paths;
    for (const auto& item : selected) {
        paths.append(SftpClient::cleanRemotePath(m_client->currentDirectory(), item.name));
    }
    QGuiApplication::clipboard()->setText(paths.join("\n"));
    m_statusLabel->setText(QString("Copied %1 path(s) to clipboard.").arg(paths.size()));
}

void SftpBrowserWidget::onFilterTextChanged(const QString& filterText) {
    Q_UNUSED(filterText);
    populateTable(m_currentFiles);
}

void SftpBrowserWidget::onItemDoubleClicked(QTableWidgetItem* item) {
    if (!item) return;
    auto info = fileInfoFromRow(item->row());
    if (!info) return;

    if (info->isDirectory || info->isSymlink) {
        if (info->isSymlink) {
            m_pendingSymlinkNavigation = info->name;
        } else {
            m_pendingSymlinkNavigation.clear();
        }
        QString target = SftpClient::cleanRemotePath(m_client->currentDirectory(), info->name);
        navigateTo(target);
    } else {
        onDownloadClicked();
    }
}

void SftpBrowserWidget::onContextMenuRequested(const QPoint& pos) {
    auto item = m_table->itemAt(pos);
    auto selected = selectedFiles();

    QMenu menu(this);
    if (!selected.isEmpty()) {
        if (selected.size() == 1 && (selected.first().isDirectory || selected.first().isSymlink)) {
            menu.addAction(IconHelper::folderOpenIcon(), "Open Folder / Follow Symlink", this, [this, selected]() {
                if (selected.first().isSymlink) {
                    m_pendingSymlinkNavigation = selected.first().name;
                } else {
                    m_pendingSymlinkNavigation.clear();
                }
                QString target = SftpClient::cleanRemotePath(m_client->currentDirectory(), selected.first().name);
                navigateTo(target);
            });
            menu.addSeparator();
        }
        menu.addAction(IconHelper::downloadIcon(), "Download to Local...", this, &SftpBrowserWidget::onDownloadClicked);
        menu.addAction("Copy Remote Path", this, &SftpBrowserWidget::onCopyPathClicked);
        if (selected.size() == 1) {
            menu.addAction("Rename...", this, &SftpBrowserWidget::onRenameClicked);
        }
        menu.addAction("Permissions (chmod)...", this, &SftpBrowserWidget::onChmodClicked);
        menu.addAction(IconHelper::trashIcon(), "Delete", this, &SftpBrowserWidget::onDeleteClicked);
        menu.addSeparator();
    }

    menu.addAction(IconHelper::uploadIcon(), "Upload Local Files Here...", this, &SftpBrowserWidget::onUploadClicked);
    menu.addAction(IconHelper::folderIcon(), "Create New Folder...", this, &SftpBrowserWidget::onNewFolderClicked);
    menu.addAction(IconHelper::linkIcon(), "Create Symbolic Link...", this, &SftpBrowserWidget::onNewSymlinkClicked);
    menu.addAction(IconHelper::refreshIcon(), "Refresh", this, &SftpBrowserWidget::onRefreshClicked);

    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void SftpBrowserWidget::onNewSymlinkClicked() {
    bool ok = false;
    QString target = QInputDialog::getText(this, "Create Symbolic Link",
        "Target path (remote file or directory to point to):", QLineEdit::Normal, "", &ok);
    if (!ok || target.trimmed().isEmpty()) return;

    QString linkName = QInputDialog::getText(this, "Create Symbolic Link",
        "Link name:", QLineEdit::Normal, "", &ok);
    if (!ok || linkName.trimmed().isEmpty()) return;

    QString remoteLinkPath = SftpClient::cleanRemotePath(m_client->currentDirectory(), linkName.trimmed());
    m_client->createSymlink(target.trimmed(), remoteLinkPath);
}

void SftpBrowserWidget::onFilesDropped(const QStringList& localPaths) {
    if (localPaths.isEmpty()) return;

    auto btn = QMessageBox::question(this, "Upload Dropped Files",
                                     QString("Upload %1 file(s) to current remote directory '%2'?")
                                     .arg(localPaths.size())
                                     .arg(m_client->currentDirectory()),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (btn != QMessageBox::Yes) return;

    for (const QString& file : localPaths) {
        QFileInfo fi(file);
        QString id = m_client->uploadFile(file, m_client->currentDirectory());
        if (!id.isEmpty()) {
            addTransferRecord(id, fi.fileName(), file, file, true, fi.isDir(), fi.size());
        }
    }
}

} // namespace NiceTerm
