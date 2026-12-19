#ifndef NICETERM_SSHCONFIGIMPORTDIALOG_H
#define NICETERM_SSHCONFIGIMPORTDIALOG_H

#include <QDialog>
#include <QTableWidget>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include "../core/SessionConfig.h"
#include "../backend/SshConfigParser.h"

namespace NiceTerm {

class SshConfigImportDialog : public QDialog {
    Q_OBJECT
public:
    explicit SshConfigImportDialog(const QString& configFilePath, QWidget* parent = nullptr);

    QList<SessionConfig> selectedSessions() const;
    QString targetFolder() const;
    bool updateExisting() const;
    bool importKeysToVault() const;
    static int applyImport(const SshConfigImportDialog& dlg, QWidget* parent);

private slots:
    void selectAll(bool select);
    void updateSelectedCount();

private:
    void setupUi();
    void populateTable();

    QString m_configFilePath;
    QList<SshConfigEntry> m_entries;

    QLabel* m_headerLabel = nullptr;
    QTableWidget* m_table = nullptr;
    QComboBox* m_folderCombo = nullptr;
    QCheckBox* m_updateExistingCheck = nullptr;
    QCheckBox* m_importKeysToVaultCheck = nullptr;
    QPushButton* m_importBtn = nullptr;
    QLabel* m_statusLabel = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SSHCONFIGIMPORTDIALOG_H

