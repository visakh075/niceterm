#include "TilingContainer.h"
#include <QVBoxLayout>

namespace NiceTerm {

TilingContainer::TilingContainer(QWidget* parent)
    : QWidget(parent)
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_rootSplitter = new QSplitter(Qt::Horizontal, this);
    m_rootSplitter->setChildrenCollapsible(false);
    layout->addWidget(m_rootSplitter);
}

TerminalPane* TilingContainer::createAndAddPane(const SessionConfig& config) {
    auto pane = new TerminalPane(config, this);
    addPane(pane);
    pane->connectSession();
    return pane;
}

void TilingContainer::addPane(TerminalPane* pane) {
    if (!pane || m_panes.contains(pane)) return;

    m_panes.append(pane);
    wirePaneSignals(pane);

    if (m_panes.size() == 1) {
        m_tilingMethod = TilingMethod::Single;
    }

    rebuildLayout();
    setActivePane(pane);
    emit paneCountChanged(m_panes.size());

    // Once Qt completes the layout pass, ensure sizes are distributed equally
    QMetaObject::invokeMethod(this, [this]() {
        if (m_rootSplitter && m_panes.size() > 1) {
            distributeEqualSplitterSizes(m_rootSplitter);
        }
    }, Qt::QueuedConnection);
}

void TilingContainer::removePane(TerminalPane* pane) {
    if (!pane || !m_panes.contains(pane)) return;

    int idx = m_panes.indexOf(pane);
    m_panes.removeOne(pane);

    if (m_activePane == pane) {
        m_activePane = nullptr;
        if (!m_panes.isEmpty()) {
            int newIdx = std::clamp(idx, 0, m_panes.size() - 1);
            setActivePane(m_panes[newIdx]);
        }
    }

    pane->disconnectSession();
    pane->deleteLater();

    if (m_panes.isEmpty()) {
        emit empty();
    } else {
        rebuildLayout();
    }
    emit paneCountChanged(m_panes.size());
}

TerminalPane* TilingContainer::duplicatePane(TerminalPane* source) {
    TerminalPane* src = source ? source : m_activePane;
    if (!src && !m_panes.isEmpty()) {
        src = m_panes.first();
    }
    if (!src) return nullptr;

    SessionConfig newConfig = src->config();
    newConfig.name = src->config().name + " (Copy)";

    auto newPane = new TerminalPane(newConfig, this);
    addPane(newPane);
    newPane->connectSession();
    return newPane;
}

TerminalPane* TilingContainer::splitPane(TerminalPane* source, Qt::Orientation orientation) {
    TerminalPane* src = source ? source : m_activePane;
    if (!src && !m_panes.isEmpty()) {
        src = m_panes.first();
    }
    if (!src) return nullptr;

    // Use current configuration or clean default
    SessionConfig cfg = src->config();
    cfg.name = src->config().name + (orientation == Qt::Horizontal ? " [R]" : " [D]");

    if (orientation == Qt::Horizontal) {
        m_tilingMethod = TilingMethod::SplitVertical; // side-by-side
    } else {
        m_tilingMethod = TilingMethod::SplitHorizontal; // top-and-bottom
    }

    auto newPane = new TerminalPane(cfg, this);
    addPane(newPane);
    newPane->connectSession();

    // Ensure immediate half sizing
    distributeEqualSplitterSizes(m_rootSplitter);

    return newPane;
}

void TilingContainer::distributeEqualSplitterSizes(QSplitter* splitter) {
    if (!splitter || splitter->count() == 0) return;

    int count = splitter->count();
    int total = (splitter->orientation() == Qt::Horizontal) ? splitter->width() : splitter->height();
    if (total <= 0) {
        total = (splitter->orientation() == Qt::Horizontal) ? width() : height();
    }
    if (total <= 0) {
        total = 1000 * count;
    }

    int each = total / count;
    QList<int> sizes;
    for (int i = 0; i < count; ++i) {
        sizes << each;
        splitter->setStretchFactor(i, 1);
    }
    splitter->setSizes(sizes);
}

void TilingContainer::applyTilingMethod(TilingMethod method) {
    m_tilingMethod = method;
    rebuildLayout();
}

void TilingContainer::rebuildLayout() {
    // Clear root splitter
    while (m_rootSplitter->count() > 0) {
        QWidget* w = m_rootSplitter->widget(0);
        w->setParent(nullptr); // detach without deleting
    }

    if (m_panes.isEmpty()) return;

    if (m_tilingMethod == TilingMethod::Single || m_panes.size() == 1) {
        m_rootSplitter->setOrientation(Qt::Horizontal);
        m_rootSplitter->addWidget(m_panes.first());
        m_rootSplitter->setStretchFactor(0, 1);
        for (int i = 1; i < m_panes.size(); ++i) {
            m_panes[i]->hide();
        }
        m_panes.first()->show();
        distributeEqualSplitterSizes(m_rootSplitter);
        return;
    }

    for (auto* p : m_panes) {
        p->show();
    }

    if (m_tilingMethod == TilingMethod::SplitVertical) {
        // All panes side-by-side
        m_rootSplitter->setOrientation(Qt::Horizontal);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    } else if (m_tilingMethod == TilingMethod::SplitHorizontal) {
        // All panes stacked top-to-bottom
        m_rootSplitter->setOrientation(Qt::Vertical);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    } else if (m_tilingMethod == TilingMethod::Grid2x2) {
        // 2x2 grid
        m_rootSplitter->setOrientation(Qt::Vertical);
        auto topSplitter = new QSplitter(Qt::Horizontal, m_rootSplitter);
        auto bottomSplitter = new QSplitter(Qt::Horizontal, m_rootSplitter);
        topSplitter->setChildrenCollapsible(false);
        bottomSplitter->setChildrenCollapsible(false);

        for (int i = 0; i < m_panes.size(); ++i) {
            if (i < 2) {
                topSplitter->addWidget(m_panes[i]);
            } else {
                bottomSplitter->addWidget(m_panes[i]);
            }
        }
        m_rootSplitter->addWidget(topSplitter);
        if (bottomSplitter->count() > 0) {
            m_rootSplitter->addWidget(bottomSplitter);
        }

        distributeEqualSplitterSizes(topSplitter);
        distributeEqualSplitterSizes(bottomSplitter);
        distributeEqualSplitterSizes(m_rootSplitter);
    } else if (m_tilingMethod == TilingMethod::OnePlusTwo) {
        // 1 dominant on left, remaining stacked on right
        m_rootSplitter->setOrientation(Qt::Horizontal);
        m_rootSplitter->addWidget(m_panes.first());

        if (m_panes.size() > 1) {
            auto rightSplitter = new QSplitter(Qt::Vertical, m_rootSplitter);
            rightSplitter->setChildrenCollapsible(false);
            for (int i = 1; i < m_panes.size(); ++i) {
                rightSplitter->addWidget(m_panes[i]);
            }
            m_rootSplitter->addWidget(rightSplitter);
            distributeEqualSplitterSizes(rightSplitter);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    } else {
        // Default horizontal
        m_rootSplitter->setOrientation(Qt::Horizontal);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    }
}

void TilingContainer::setActivePane(TerminalPane* pane) {
    if (m_activePane == pane) return;

    if (m_activePane) {
        m_activePane->setActivePane(false);
    }
    m_activePane = pane;
    if (m_activePane) {
        m_activePane->setActivePane(true);
    }
    emit activePaneChanged(m_activePane);
}

void TilingContainer::wirePaneSignals(TerminalPane* pane) {
    connect(pane, &TerminalPane::paneFocused, this, &TilingContainer::setActivePane);
    connect(pane, &TerminalPane::duplicateRequested, this, &TilingContainer::duplicatePane);
    connect(pane, &TerminalPane::splitRequested, this, &TilingContainer::splitPane);
    connect(pane, &TerminalPane::closeRequested, this, &TilingContainer::removePane);
}

} // namespace NiceTerm

