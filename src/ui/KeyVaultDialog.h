#ifndef NICETERM_KEYVAULTDIALOG_H
#define NICETERM_KEYVAULTDIALOG_H

#include <QDialog>
#include "../core/EmbeddedKeyConfig.h"

class QTableWidget;
class QPushButton;
class QLabel;

namespace NiceTerm {

class KeyVaultDialog : public QDialog {
    Q_OBJECT
public:
    explicit KeyVaultDialog(QWidget* parent = nullptr);
    ~KeyVaultDialog() override = default;

    static bool importKeyFromFile(QWidget* parent, const QString& filePath, QString* outKeyId = nullptr);

private slots:
    void reloadKeys();
    void onImportFileClicked();
    void onPasteKeyClicked();
    void onRenameClicked();
    void onViewClicked();
    void onPassphraseClicked();
    void onExportClicked();
    void onDeleteClicked();

private:
    void setupUi();
    bool saveNewKeyFromText(const QString& defaultName, QString keyText);
    QString resolvePlainKey(const EmbeddedKeyConfig& key) const;
    QString selectedKeyId() const;

    QLabel* m_securityBanner = nullptr;
    QTableWidget* m_table = nullptr;
    QPushButton* m_importBtn = nullptr;
    QPushButton* m_pasteBtn = nullptr;
    QPushButton* m_viewBtn = nullptr;
    QPushButton* m_passphraseBtn = nullptr;
    QPushButton* m_exportBtn = nullptr;
    QPushButton* m_renameBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_KEYVAULTDIALOG_H
