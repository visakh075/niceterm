#ifndef NICETERM_TILINGCONTAINER_H
#define NICETERM_TILINGCONTAINER_H

#include <QWidget>
#include <QSplitter>
#include <QList>
#include "TerminalPane.h"
#include "../core/WorkspaceConfig.h"

namespace NiceTerm {

enum class TilingMethod {
    Single,
    SplitVertical,
    SplitHorizontal,
    Grid2x2,
    OnePlusTwo,
    Custom,
    Free = Custom
};

enum class DropZone {
    None,
    Left,
    Right,
    Top,
    Bottom,
    Center
};

class DropOverlayWidget;

class TilingContainer : public QWidget {
    Q_OBJECT
public:
    explicit TilingContainer(QWidget* parent = nullptr);
    ~TilingContainer() override { disconnect(); }

    TerminalPane* createAndAddPane(const SessionConfig& config);
    void addPane(TerminalPane* pane);
    void insertPaneAt(TerminalPane* pane, int index, DropZone zone = DropZone::Center);
    void detachPane(TerminalPane* pane);
    void removePane(TerminalPane* pane);

    TerminalPane* duplicatePane(TerminalPane* source);
    TerminalPane* splitPane(TerminalPane* source, Qt::Orientation orientation);
    void splitPaneNode(TerminalPane* targetPane, TerminalPane* newPane, Qt::Orientation orientation, bool insertBefore = false);
    void simplifySplitterTree(QSplitter* splitter);

    void applyTilingMethod(TilingMethod method);
    TilingMethod currentTilingMethod() const {
        if (m_panes.size() <= 1) return TilingMethod::Single;
        if (m_tilingMethod == TilingMethod::Custom && m_panes.size() == 2) {
            if (m_rootSplitter && m_rootSplitter->count() == 2) {
                return (m_rootSplitter->orientation() == Qt::Horizontal)
                    ? TilingMethod::SplitVertical
                    : TilingMethod::SplitHorizontal;
            }
        }
        return m_tilingMethod;
    }

    TerminalPane* activePane() const { return m_activePane; }
    void setActivePane(TerminalPane* pane);

    QList<TerminalPane*> panes() const { return m_panes; }
    int paneCount() const { return m_panes.size(); }

    TerminalPane* paneAt(const QPoint& pos) const;
    DropZone calculateDropZone(const QPoint& pos) const;
    QRect calculateDropRect(DropZone zone) const;
    DropZone calculateDropZoneForPane(TerminalPane* targetPane, const QPoint& pos) const;
    QRect calculateDropRectForPane(TerminalPane* targetPane, DropZone zone) const;

    void handleDrop(QDropEvent* event) { dropEvent(event); }

    bool isTabLoggingActive() const;
    bool startTabLogging(const QString& baseFolder = QString());
    void stopTabLogging();

    void applyTheme();

    WorkspaceNode exportLayout() const;
    void restoreLayout(const WorkspaceNode& root, bool deferSftpConnect = false);

signals:
    void activePaneChanged(TerminalPane* pane);
    void paneCountChanged(int count);
    void detachPaneRequested(TerminalPane* pane);
    void tabLoggingStateChanged(bool active);
    void paneLoggingChanged();
    void textCopied(const QString& summary);
    void empty();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void rebuildLayout();
    void distributeEqualSplitterSizes(QSplitter* splitter);
    void wirePaneSignals(TerminalPane* pane);

    QList<TerminalPane*> m_panes;
    TerminalPane* m_activePane = nullptr;
    TilingMethod m_tilingMethod = TilingMethod::Single;

    QSplitter* m_rootSplitter = nullptr;
    DropOverlayWidget* m_overlay = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_TILINGCONTAINER_H

