#ifndef NICETERM_APPLOGWIDGET_H
#define NICETERM_APPLOGWIDGET_H

#include <QWidget>
#include <QStringList>

class QPlainTextEdit;
class QLineEdit;
class QCheckBox;
class QLabel;
class QPushButton;
class QTimer;
class QFileSystemWatcher;

namespace NiceTerm {

class AppLogWidget : public QWidget {
    Q_OBJECT
public:
    explicit AppLogWidget(QWidget* parent = nullptr);
    ~AppLogWidget() override = default;

public slots:
    void reloadLog();
    void applyTheme();

private slots:
    void onFilterChanged();
    void onClearViewClicked();
    void onCopyAllClicked();
    void onOpenFolderClicked();

private:
    void setupUi();
    void renderFilteredLines();

    QLabel* m_titleLabel = nullptr;
    QLabel* m_pathLabel = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QCheckBox* m_autoScrollCheck = nullptr;
    QPushButton* m_refreshBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QPushButton* m_copyBtn = nullptr;
    QPushButton* m_openFolderBtn = nullptr;
    QPlainTextEdit* m_logView = nullptr;

    QFileSystemWatcher* m_watcher = nullptr;
    QTimer* m_pollTimer = nullptr;
    qint64 m_lastSize = -1;
    qint64 m_clearOffset = 0;
    QStringList m_allLines;
};

} // namespace NiceTerm

#endif // NICETERM_APPLOGWIDGET_H
