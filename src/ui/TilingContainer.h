#ifndef NICETERM_TILINGCONTAINER_H
#define NICETERM_TILINGCONTAINER_H

#include <QWidget>
#include <QSplitter>
#include <QList>
#include "TerminalPane.h"

namespace NiceTerm {

enum class TilingMethod {
    Single,
    SplitVertical,
    SplitHorizontal,
    Grid2x2,
    OnePlusTwo,
    Custom
};

class TilingContainer : public QWidget {
    Q_OBJECT
public:
    explicit TilingContainer(QWidget* parent = nullptr);
    ~TilingContainer() override = default;

    TerminalPane* createAndAddPane(const SessionConfig& config);
    void addPane(TerminalPane* pane);
    void removePane(TerminalPane* pane);

    TerminalPane* duplicatePane(TerminalPane* source);
    TerminalPane* splitPane(TerminalPane* source, Qt::Orientation orientation);

    void applyTilingMethod(TilingMethod method);
    TilingMethod currentTilingMethod() const { return m_tilingMethod; }

    TerminalPane* activePane() const { return m_activePane; }
    void setActivePane(TerminalPane* pane);

    QList<TerminalPane*> panes() const { return m_panes; }
    int paneCount() const { return m_panes.size(); }

signals:
    void activePaneChanged(TerminalPane* pane);
    void paneCountChanged(int count);
    void empty();

private:
    void rebuildLayout();
    void distributeEqualSplitterSizes(QSplitter* splitter);
    void wirePaneSignals(TerminalPane* pane);

    QList<TerminalPane*> m_panes;
    TerminalPane* m_activePane = nullptr;
    TilingMethod m_tilingMethod = TilingMethod::Single;

    QSplitter* m_rootSplitter = nullptr;
};

} // namespace NiceTerm

#endif // NICETERM_TILINGCONTAINER_H

