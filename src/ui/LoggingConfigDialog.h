#ifndef NICETERM_LOGGINGCONFIGDIALOG_H
#define NICETERM_LOGGINGCONFIGDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QToolButton>
#include <QPushButton>
#include <QFontComboBox>
#include <QSpinBox>
#include <QTabWidget>

namespace NiceTerm {

class LoggingConfigDialog : public QDialog {
    Q_OBJECT
public:
    explicit LoggingConfigDialog(QWidget* parent = nullptr);

private slots:
    void onBrowseDirectory();
    void onOpenDirectory();
    void onBrowseSessionsFile();
    void onTimestampFormatChanged(const QString& format);
    void onSshModeChanged(int index);
    void onBrowseSshBinary();
    void updateFontPreview();
    void onSaveClicked();
    void onResetDefaultsClicked();

private:
    void setupUi();
    void loadValues();

    QLineEdit* m_logDirEdit = nullptr;
    QToolButton* m_browseDirBtn = nullptr;
    QToolButton* m_openDirBtn = nullptr;

    QComboBox* m_logModeCombo = nullptr;
    QLineEdit* m_timestampEdit = nullptr;
    QLabel* m_timestampPreviewLabel = nullptr;

    QLineEdit* m_patternEdit = nullptr;
    QCheckBox* m_autoLogCheck = nullptr;
    QCheckBox* m_logAppendCheck = nullptr;

    QLineEdit* m_sessionsFileEdit = nullptr;
    QToolButton* m_browseSessionsBtn = nullptr;

    // SSH Client Executable
    QComboBox* m_sshModeCombo = nullptr;
    QLineEdit* m_customSshEdit = nullptr;
    QToolButton* m_browseSshBtn = nullptr;
    QLabel* m_sshDetectedLabel = nullptr;

    // Terminal Font & Appearance
    QFontComboBox* m_terminalFontCombo = nullptr;
    QSpinBox* m_terminalFontSizeSpin = nullptr;
    QLabel* m_fontPreviewLabel = nullptr;

    QPushButton* m_saveBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_resetBtn = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_LOGGINGCONFIGDIALOG_H

