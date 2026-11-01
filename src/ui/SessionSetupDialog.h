#ifndef NICETERM_SESSIONSETUPDIALOG_H
#define NICETERM_SESSIONSETUPDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>

namespace NiceTerm {

class SessionSetupDialog : public QDialog {
    Q_OBJECT
public:
    explicit SessionSetupDialog(const QString& missingPath = QString(), QWidget* parent = nullptr);

    QString selectedFilePath() const { return m_selectedPath; }
    QString enteredPassphrase() const { return m_passphrase; }
    bool wasCreated() const { return m_wasCreated; }

private slots:
    void onOpenExistingClicked();
    void onCreateClicked();
    void onLockCheckboxToggled(bool checked);
    void onBrowseCreatePath();

private:
    void setupUi();

    QString m_missingPath;
    QString m_selectedPath;
    QString m_passphrase;
    bool m_wasCreated = false;

    QLineEdit* m_createPathEdit = nullptr;
    QCheckBox* m_lockCheckBox = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QLineEdit* m_confirmPasswordEdit = nullptr;
    QLabel* m_errorLabel = nullptr;
    QPushButton* m_createBtn = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONSETUPDIALOG_H

