#ifndef NICETERM_PORTFORWARDDIALOG_H
#define NICETERM_PORTFORWARDDIALOG_H

#include <QDialog>
#include <QPointer>
#include "../core/SessionConfig.h"

class QTableWidget;
class QComboBox;
class QLineEdit;
class QPushButton;
class QLabel;

namespace NiceTerm {

class SshBackend;

class PortForwardDialog : public QDialog {
    Q_OBJECT
public:
    explicit PortForwardDialog(SshBackend* backend, const SessionConfig& config, QWidget* parent = nullptr);
    ~PortForwardDialog() override = default;

private slots:
    void reloadForwards();
    void onAddClicked();
    void onCancelSelectedClicked();
    void onSaveToSessionClicked();

private:
    void setupUi();

    QPointer<SshBackend> m_backend;
    SessionConfig m_config;
    QLabel* m_statusLabel = nullptr;
    QTableWidget* m_table = nullptr;
    QComboBox* m_typeCombo = nullptr;
    QLineEdit* m_specEdit = nullptr;
    QPushButton* m_addBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_saveSessionBtn = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_PORTFORWARDDIALOG_H
