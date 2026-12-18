#include "PortForwardDialog.h"
#include "IconHelper.h"
#include "Theme.h"
#include "../backend/SshBackend.h"
#include "../core/ConfigManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QMessageBox>

namespace NiceTerm {

PortForwardDialog::PortForwardDialog(SshBackend* backend, const SessionConfig& config, QWidget* parent)
    : QDialog(parent), m_backend(backend), m_config(config)
{
    setWindowTitle(QString("Port Manager — %1").arg(config.name.isEmpty() ? config.host : config.name));
    setSizeGripEnabled(true);
    setMinimumSize(500, 340);
    resize(640, 420);
    setupUi();
    reloadForwards();
}

void PortForwardDialog::setupUi() {
    auto layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    m_table = new QTableWidget(0, 2, this);
    m_table->setHorizontalHeaderLabels({"Type", "Forwarding Rule"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    layout->addWidget(m_table, 1);

    auto addRow = new QHBoxLayout();
    m_typeCombo = new QComboBox(this);
    m_typeCombo->addItem("Local (-L)", "L");
    m_typeCombo->addItem("Remote (-R)", "R");
    m_typeCombo->addItem("Dynamic SOCKS5 (-D)", "D");

    m_specEdit = new QLineEdit(this);
    m_specEdit->setPlaceholderText("8080:localhost:80");
    connect(m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        QString t = m_typeCombo->currentData().toString();
        m_specEdit->setPlaceholderText(t == "D" ? "1080 or 127.0.0.1:1080" : "8080:localhost:80");
    });
    connect(m_specEdit, &QLineEdit::returnPressed, this, &PortForwardDialog::onAddClicked);

    m_addBtn = new QPushButton(IconHelper::plusIcon(), "Add Forward", this);
    connect(m_addBtn, &QPushButton::clicked, this, &PortForwardDialog::onAddClicked);

    addRow->addWidget(m_typeCombo);
    addRow->addWidget(m_specEdit, 1);
    addRow->addWidget(m_addBtn);
    layout->addLayout(addRow);

    auto btnRow = new QHBoxLayout();
    m_cancelBtn = new QPushButton(IconHelper::trashIcon(), "Cancel Selected", this);
    m_saveSessionBtn = new QPushButton(IconHelper::checkIcon(), "Save to Session", this);
    auto closeBtn = new QPushButton(IconHelper::closeIcon(), "Close", this);

    connect(m_cancelBtn, &QPushButton::clicked, this, &PortForwardDialog::onCancelSelectedClicked);
    connect(m_saveSessionBtn, &QPushButton::clicked, this, &PortForwardDialog::onSaveToSessionClicked);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        bool supported = m_backend && m_backend->supportsMuxForwarding();
        m_cancelBtn->setEnabled(supported && !m_table->selectedItems().isEmpty());
    });

    btnRow->addWidget(m_cancelBtn);
    btnRow->addWidget(m_saveSessionBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);
}

void PortForwardDialog::reloadForwards() {
    bool supported = m_backend && m_backend->supportsMuxForwarding();
    const auto& c = Theme::colors();
    if (supported) {
        m_statusLabel->setText("Connected via SSH ControlMaster mux. Changes apply immediately without reconnecting.");
        m_statusLabel->setStyleSheet(QString("color: %1;").arg(c.textMuted));
    } else {
        m_statusLabel->setText("Live mux forwarding requires an active SSH connection on Linux/macOS.");
        m_statusLabel->setStyleSheet(QString("color: %1;").arg(c.statusYellow));
    }

    m_addBtn->setEnabled(supported);
    m_specEdit->setEnabled(supported);
    m_typeCombo->setEnabled(supported);
    m_saveSessionBtn->setVisible(!m_config.id.isEmpty() && ConfigManager::instance().hasSession(m_config.id));

    m_table->setRowCount(0);
    if (!m_backend) {
        m_cancelBtn->setEnabled(false);
        return;
    }

    auto addItems = [this](const QString& typeCode, const QString& label, const QStringList& specs) {
        for (const QString& s : specs) {
            int row = m_table->rowCount();
            m_table->insertRow(row);
            auto typeItem = new QTableWidgetItem(label);
            typeItem->setData(Qt::UserRole, typeCode);
            m_table->setItem(row, 0, typeItem);
            m_table->setItem(row, 1, new QTableWidgetItem(s));
        }
    };

    addItems("L", "Local (-L)", m_backend->activeLocalForwards());
    addItems("R", "Remote (-R)", m_backend->activeRemoteForwards());
    addItems("D", "Dynamic (-D)", m_backend->activeDynamicForwards());

    m_cancelBtn->setEnabled(supported && !m_table->selectedItems().isEmpty());
}

void PortForwardDialog::onAddClicked() {
    if (!m_backend) return;
    QString type = m_typeCombo->currentData().toString();
    QString spec = m_specEdit->text().trimmed();
    if (spec.isEmpty()) return;

    QString err;
    if (!m_backend->addPortForward(type, spec, &err)) {
        QMessageBox::warning(this, "Add Port Forward Failed", err);
        return;
    }
    m_specEdit->clear();
    reloadForwards();
}

void PortForwardDialog::onCancelSelectedClicked() {
    if (!m_backend) return;
    auto items = m_table->selectedItems();
    if (items.isEmpty()) return;
    int row = items.first()->row();
    QString type = m_table->item(row, 0)->data(Qt::UserRole).toString();
    QString spec = m_table->item(row, 1)->text();

    QString err;
    if (!m_backend->cancelPortForward(type, spec, &err)) {
        QMessageBox::warning(this, "Cancel Port Forward Failed", err);
        return;
    }
    reloadForwards();
}

void PortForwardDialog::onSaveToSessionClicked() {
    if (!m_backend || m_config.id.isEmpty() || !ConfigManager::instance().hasSession(m_config.id)) return;
    SessionConfig saved = ConfigManager::instance().getSession(m_config.id);
    saved.localForwards = m_backend->activeLocalForwards();
    saved.localForward = saved.localForwards.join(", ");
    saved.remoteForwards = m_backend->activeRemoteForwards();
    saved.remoteForward = saved.remoteForwards.join(", ");
    saved.dynamicForward = m_backend->activeDynamicForwards().isEmpty()
        ? QString()
        : m_backend->activeDynamicForwards().first();
    ConfigManager::instance().updateSession(saved);
    QMessageBox::information(this, "Saved", "Active port forwards have been saved to this session.");
}

} // namespace NiceTerm
