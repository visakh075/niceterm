#ifndef NICETERM_NICETABBAR_H
#define NICETERM_NICETABBAR_H

#include <QTabBar>
#include <QPoint>

namespace NiceTerm {

class TerminalPane;
class TilingContainer;

class NiceTabBar : public QTabBar {
    Q_OBJECT
public:
    explicit NiceTabBar(QWidget* parent = nullptr);
    ~NiceTabBar() override = default;

    void handleDrop(QDropEvent* event) { dropEvent(event); }

signals:
    void tabClubRequested(int sourceTabIndex, int targetTabIndex);
    void paneDropOnTabRequested(TerminalPane* pane, int targetTabIndex);
    void paneDropOnNewTabRequested(TerminalPane* pane);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void startTabDrag(int tabIndex, const QPoint& hotSpot);

    QPoint m_dragStartPos;
    int m_dragTabIndex = -1;
    bool m_dragInitiated = false;
};

} // namespace NiceTerm

#endif // NICETERM_NICETABBAR_H

