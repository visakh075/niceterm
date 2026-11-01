#ifndef NICETERM_SESSIONUNLOCKDIALOG_H
#define NICETERM_SESSIONUNLOCKDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

namespace NiceTerm {

class SessionUnlockDialog : public QDialog {
    Q_OBJECT
public:
    enum Action {
        Unlocked,
        OpenAnother,
        CreateNew,
        Cancelled
    };

    explicit SessionUnlockDialog(const QString& filePath, QWidget* parent = nullptr);

    Action actionResult() const { return m_action; }
    QString enteredPassphrase() const { return m_passphrase; }

private slots:
    void onUnlockClicked();
    void onOpenAnotherClicked();
    void onCreateNewClicked();
    void toggleShowPassword();

private:
    void setupUi();

    QString m_filePath;
    Action m_action = Cancelled;
    QString m_passphrase;

    QLineEdit* m_passwordEdit = nullptr;
    QLabel* m_errorLabel = nullptr;
    QPushButton* m_showPassBtn = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_SESSIONUNLOCKDIALOG_H

