#include "TilingContainer.h"
#include "DropOverlayWidget.h"
#include "TabManager.h"
#include "SftpBrowserDialog.h"
#include "../core/AppConfig.h"
#include <QTimer>
#include <QVBoxLayout>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDataStream>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QDateTime>
#include <algorithm>

namespace NiceTerm {

TilingContainer::TilingContainer(QWidget* parent)
    : QWidget(parent)
{
    setAcceptDrops(true);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_rootSplitter = new QSplitter(Qt::Horizontal, this);
    m_rootSplitter->setChildrenCollapsible(false);
    layout->addWidget(m_rootSplitter);

    m_overlay = new DropOverlayWidget(this);
}

TerminalPane* TilingContainer::createAndAddPane(const SessionConfig& config) {
    auto pane = new TerminalPane(config, this);
    addPane(pane);
    pane->connectSession();
    return pane;
}

void TilingContainer::addPane(TerminalPane* pane) {
    if (!pane || m_panes.contains(pane)) return;

    if (m_panes.isEmpty()) {
        m_tilingMethod = TilingMethod::Single;
        m_panes.append(pane);
        wirePaneSignals(pane);
        m_rootSplitter->addWidget(pane);
        pane->show();
        setActivePane(pane);
        emit paneCountChanged(1);
        distributeEqualSplitterSizes(m_rootSplitter);
        return;
    }

    if (m_tilingMethod != TilingMethod::Custom) {
        m_panes.append(pane);
        wirePaneSignals(pane);
        if (m_tilingMethod == TilingMethod::Single) {
            m_tilingMethod = TilingMethod::SplitVertical;
        }
        rebuildLayout();
        setActivePane(pane);
        emit paneCountChanged(m_panes.size());
        return;
    }

    insertPaneAt(pane, m_panes.size(), DropZone::Center);
}

void TilingContainer::insertPaneAt(TerminalPane* pane, int index, DropZone zone) {
    Q_UNUSED(index);
    if (!pane || m_panes.contains(pane)) return;

    if (m_panes.isEmpty()) {
        m_tilingMethod = TilingMethod::Single;
        m_panes.append(pane);
        wirePaneSignals(pane);
        m_rootSplitter->addWidget(pane);
        pane->show();
        setActivePane(pane);
        emit paneCountChanged(1);
        distributeEqualSplitterSizes(m_rootSplitter);
        return;
    }

    TerminalPane* target = m_activePane ? m_activePane : m_panes.last();
    Qt::Orientation orient = (zone == DropZone::Top || zone == DropZone::Bottom) ? Qt::Vertical : Qt::Horizontal;
    bool insertBefore = (zone == DropZone::Left || zone == DropZone::Top);

    splitPaneNode(target, pane, orient, insertBefore);
}

void TilingContainer::splitPaneNode(TerminalPane* targetPane, TerminalPane* newPane, Qt::Orientation orientation, bool insertBefore) {
    if (!targetPane || !newPane) return;

    if (!m_panes.contains(newPane)) {
        m_panes.append(newPane);
        wirePaneSignals(newPane);
    }

    QSplitter* parentSplitter = qobject_cast<QSplitter*>(targetPane->parentWidget());
    if (!parentSplitter) {
        parentSplitter = m_rootSplitter;
    }

    if (m_panes.size() == 2 && parentSplitter == m_rootSplitter && m_rootSplitter->count() <= 1) {
        m_rootSplitter->setOrientation(orientation);
        m_tilingMethod = (orientation == Qt::Horizontal) ? TilingMethod::SplitVertical : TilingMethod::SplitHorizontal;
        m_rootSplitter->addWidget(targetPane);
        if (insertBefore) {
            m_rootSplitter->insertWidget(0, newPane);
        } else {
            m_rootSplitter->addWidget(newPane);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
        targetPane->show();
        newPane->show();
        setActivePane(newPane);
        emit paneCountChanged(m_panes.size());
        return;
    }

    m_tilingMethod = TilingMethod::Custom;

    if (parentSplitter->orientation() == orientation) {
        int idx = parentSplitter->indexOf(targetPane);
        int insertIdx = insertBefore ? idx : idx + 1;
        parentSplitter->insertWidget(insertIdx, newPane);
        distributeEqualSplitterSizes(parentSplitter);
    } else {
        int idx = parentSplitter->indexOf(targetPane);
        QList<int> origSizes = parentSplitter->sizes();

        auto childSplitter = new QSplitter(orientation, parentSplitter);
        childSplitter->setChildrenCollapsible(false);

        if (insertBefore) {
            childSplitter->addWidget(newPane);
            childSplitter->addWidget(targetPane);
        } else {
            childSplitter->addWidget(targetPane);
            childSplitter->addWidget(newPane);
        }
        distributeEqualSplitterSizes(childSplitter);

        parentSplitter->insertWidget(idx, childSplitter);
        if (!origSizes.isEmpty()) {
            parentSplitter->setSizes(origSizes);
        }
    }

    targetPane->show();
    newPane->show();
    setActivePane(newPane);
    emit paneCountChanged(m_panes.size());
}

void TilingContainer::simplifySplitterTree(QSplitter* splitter) {
    if (!splitter) return;

    // First simplify any child splitters bottom-up
    for (int i = splitter->count() - 1; i >= 0; --i) {
        auto child = qobject_cast<QSplitter*>(splitter->widget(i));
        if (child) {
            simplifySplitterTree(child);
        }
    }

    if (splitter != m_rootSplitter) {
        if (splitter->count() == 0) {
            QSplitter* parent = qobject_cast<QSplitter*>(splitter->parentWidget());
            splitter->setParent(nullptr);
            splitter->deleteLater();
            simplifySplitterTree(parent);
            return;
        } else if (splitter->count() == 1) {
            QWidget* remaining = splitter->widget(0);
            QSplitter* parent = qobject_cast<QSplitter*>(splitter->parentWidget());
            if (parent) {
                int idx = parent->indexOf(splitter);
                QList<int> origSizes = parent->sizes();
                remaining->setParent(parent);
                parent->insertWidget(idx, remaining);
                splitter->setParent(nullptr);
                splitter->deleteLater();
                if (!origSizes.isEmpty()) {
                    parent->setSizes(origSizes);
                }
                distributeEqualSplitterSizes(parent);
                simplifySplitterTree(parent);
                return;
            }
        }
    } else {
        if (m_panes.size() == 1) {
            m_tilingMethod = TilingMethod::Single;
            TerminalPane* solePane = m_panes.first();
            if (solePane->parentWidget() != m_rootSplitter) {
                solePane->setParent(m_rootSplitter);
                m_rootSplitter->addWidget(solePane);
            }
            while (m_rootSplitter->count() > 0) {
                QWidget* w = m_rootSplitter->widget(0);
                if (w != solePane) {
                    w->setParent(nullptr);
                    w->deleteLater();
                } else {
                    break;
                }
            }
            solePane->show();
            distributeEqualSplitterSizes(m_rootSplitter);
        }
    }
}

void TilingContainer::detachPane(TerminalPane* pane) {
    if (!pane || !m_panes.contains(pane)) return;

    disconnect(pane, &TerminalPane::paneFocused, this, &TilingContainer::setActivePane);
    disconnect(pane, &TerminalPane::duplicateRequested, this, &TilingContainer::duplicatePane);
    disconnect(pane, &TerminalPane::splitRequested, this, &TilingContainer::splitPane);
    disconnect(pane, &TerminalPane::detachRequested, this, &TilingContainer::detachPaneRequested);
    disconnect(pane, &TerminalPane::closeRequested, this, &TilingContainer::removePane);

    int idx = m_panes.indexOf(pane);
    m_panes.removeOne(pane);

    if (m_activePane == pane) {
        m_activePane = nullptr;
        if (!m_panes.isEmpty()) {
            int newIdx = std::clamp(idx, 0, static_cast<int>(m_panes.size()) - 1);
            setActivePane(m_panes[newIdx]);
        }
    }

    QSplitter* parentSplitter = qobject_cast<QSplitter*>(pane->parentWidget());
    pane->setParent(nullptr);

    if (m_panes.isEmpty()) {
        emit empty();
    } else {
        simplifySplitterTree(parentSplitter);
        if (m_panes.size() == 1) {
            m_tilingMethod = TilingMethod::Single;
        }
    }
    emit paneCountChanged(m_panes.size());
}

void TilingContainer::removePane(TerminalPane* pane) {
    if (!pane || !m_panes.contains(pane)) return;

    int idx = m_panes.indexOf(pane);
    m_panes.removeOne(pane);

    if (m_activePane == pane) {
        m_activePane = nullptr;
        if (!m_panes.isEmpty()) {
            int newIdx = std::clamp(idx, 0, static_cast<int>(m_panes.size()) - 1);
            setActivePane(m_panes[newIdx]);
        }
    }

    QSplitter* parentSplitter = qobject_cast<QSplitter*>(pane->parentWidget());
    pane->disconnectSession();
    pane->deleteLater();

    if (m_panes.isEmpty()) {
        emit empty();
    } else {
        simplifySplitterTree(parentSplitter);
        if (m_panes.size() == 1) {
            m_tilingMethod = TilingMethod::Single;
        }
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
    newPane->connectSession();

    splitPaneNode(src, newPane, Qt::Horizontal, false);
    return newPane;
}

TerminalPane* TilingContainer::splitPane(TerminalPane* source, Qt::Orientation orientation) {
    TerminalPane* src = source ? source : m_activePane;
    if (!src && !m_panes.isEmpty()) {
        src = m_panes.first();
    }
    if (!src) return nullptr;

    SessionConfig cfg = src->config();
    cfg.name = src->config().name + (orientation == Qt::Horizontal ? " [R]" : " [D]");

    auto newPane = new TerminalPane(cfg, this);
    newPane->connectSession();

    splitPaneNode(src, newPane, orientation, false);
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
    if (m_tilingMethod == TilingMethod::Custom) {
        for (auto p : m_panes) {
            p->show();
        }
        return;
    }

    // Clear root splitter and safely delete intermediate splitters
    while (m_rootSplitter->count() > 0) {
        QWidget* w = m_rootSplitter->widget(0);
        w->setParent(nullptr);
        if (!m_panes.contains(qobject_cast<TerminalPane*>(w))) {
            w->deleteLater();
        }
    }

    if (m_panes.isEmpty()) return;

    if (m_tilingMethod == TilingMethod::Single || m_panes.size() == 1) {
        m_rootSplitter->setOrientation(Qt::Horizontal);
        TerminalPane* shownPane = m_activePane ? m_activePane : m_panes.first();
        m_rootSplitter->addWidget(shownPane);
        m_rootSplitter->setStretchFactor(0, 1);
        for (auto p : m_panes) {
            if (p == shownPane) {
                p->show();
            } else {
                p->hide();
            }
        }
        distributeEqualSplitterSizes(m_rootSplitter);
        return;
    }

    for (auto* p : m_panes) {
        p->show();
    }

    if (m_tilingMethod == TilingMethod::SplitVertical) {
        m_rootSplitter->setOrientation(Qt::Horizontal);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    } else if (m_tilingMethod == TilingMethod::SplitHorizontal) {
        m_rootSplitter->setOrientation(Qt::Vertical);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    } else if (m_tilingMethod == TilingMethod::Grid2x2) {
        m_rootSplitter->setOrientation(Qt::Vertical);
        auto topSplitter = new QSplitter(Qt::Horizontal, m_rootSplitter);
        auto bottomSplitter = new QSplitter(Qt::Horizontal, m_rootSplitter);
        topSplitter->setChildrenCollapsible(false);
        bottomSplitter->setChildrenCollapsible(false);

        int half = (m_panes.size() + 1) / 2;
        for (int i = 0; i < m_panes.size(); ++i) {
            if (i < half) {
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
        m_rootSplitter->setOrientation(Qt::Horizontal);
        for (int i = 0; i < m_panes.size(); ++i) {
            m_rootSplitter->addWidget(m_panes[i]);
            m_rootSplitter->setStretchFactor(i, 1);
        }
        distributeEqualSplitterSizes(m_rootSplitter);
    }
}

TerminalPane* TilingContainer::paneAt(const QPoint& pos) const {
    QWidget* w = childAt(pos);
    while (w && w != this) {
        auto p = qobject_cast<TerminalPane*>(w);
        if (p && m_panes.contains(p)) {
            return p;
        }
        w = w->parentWidget();
    }
    for (auto p : m_panes) {
        if (p && p->isVisible()) {
            QRect r(p->mapTo(this, QPoint(0, 0)), p->size());
            if (r.contains(pos)) {
                return p;
            }
        }
    }
    return m_activePane ? m_activePane : (!m_panes.isEmpty() ? m_panes.first() : nullptr);
}

DropZone TilingContainer::calculateDropZone(const QPoint& pos) const {
    QRect r = rect();
    if (r.isEmpty() || !r.contains(pos)) return DropZone::None;

    double relX = (double)pos.x() / r.width();
    double relY = (double)pos.y() / r.height();

    double dLeft = relX;
    double dRight = 1.0 - relX;
    double dTop = relY;
    double dBottom = 1.0 - relY;
    double minD = std::min({dLeft, dRight, dTop, dBottom});

    if (minD > 0.3) {
        return DropZone::Center;
    }
    if (minD == dTop) return DropZone::Top;
    if (minD == dBottom) return DropZone::Bottom;
    if (minD == dLeft) return DropZone::Left;
    return DropZone::Right;
}

QRect TilingContainer::calculateDropRect(DropZone zone) const {
    QRect r = rect();
    switch (zone) {
        case DropZone::Left:
            return QRect(0, 0, r.width() / 2, r.height());
        case DropZone::Right:
            return QRect(r.width() / 2, 0, r.width() - r.width() / 2, r.height());
        case DropZone::Top:
            return QRect(0, 0, r.width(), r.height() / 2);
        case DropZone::Bottom:
            return QRect(0, r.height() / 2, r.width(), r.height() - r.height() / 2);
        case DropZone::Center:
            return r;
        default:
            return QRect();
    }
}

DropZone TilingContainer::calculateDropZoneForPane(TerminalPane* targetPane, const QPoint& pos) const {
    if (!targetPane) {
        return calculateDropZone(pos);
    }
    QPoint pt = targetPane->mapFrom(this, pos);
    QRect r = targetPane->rect();
    if (r.isEmpty()) return DropZone::Center;

    double relX = (double)pt.x() / r.width();
    double relY = (double)pt.y() / r.height();

    double dLeft = relX;
    double dRight = 1.0 - relX;
    double dTop = relY;
    double dBottom = 1.0 - relY;
    double minD = std::min({dLeft, dRight, dTop, dBottom});

    if (minD > 0.3) {
        return DropZone::Center;
    }
    if (minD == dTop) return DropZone::Top;
    if (minD == dBottom) return DropZone::Bottom;
    if (minD == dLeft) return DropZone::Left;
    return DropZone::Right;
}

QRect TilingContainer::calculateDropRectForPane(TerminalPane* targetPane, DropZone zone) const {
    if (!targetPane) {
        return calculateDropRect(zone);
    }
    QRect r = targetPane->rect();
    QRect localRect;
    switch (zone) {
        case DropZone::Left:
            localRect = QRect(0, 0, r.width() / 2, r.height());
            break;
        case DropZone::Right:
            localRect = QRect(r.width() / 2, 0, r.width() - r.width() / 2, r.height());
            break;
        case DropZone::Top:
            localRect = QRect(0, 0, r.width(), r.height() / 2);
            break;
        case DropZone::Bottom:
            localRect = QRect(0, r.height() / 2, r.width(), r.height() - r.height() / 2);
            break;
        case DropZone::Center:
        default:
            localRect = r;
            break;
    }
    QPoint tl = targetPane->mapTo(this, localRect.topLeft());
    return QRect(tl, localRect.size());
}

void TilingContainer::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-tab") ||
        event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        event->acceptProposedAction();
        TerminalPane* targetPane = paneAt(event->pos());
        DropZone zone = calculateDropZoneForPane(targetPane, event->pos());
        if (m_overlay) {
            m_overlay->setTargetRect(calculateDropRectForPane(targetPane, zone));
        }
    } else {
        event->ignore();
    }
}

void TilingContainer::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-tab") ||
        event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        event->acceptProposedAction();
        TerminalPane* targetPane = paneAt(event->pos());
        DropZone zone = calculateDropZoneForPane(targetPane, event->pos());
        if (m_overlay) {
            m_overlay->setTargetRect(calculateDropRectForPane(targetPane, zone));
        }
    } else {
        event->ignore();
    }
}

void TilingContainer::dragLeaveEvent(QDragLeaveEvent* event) {
    Q_UNUSED(event);
    if (m_overlay) {
        m_overlay->hideOverlay();
    }
}

void TilingContainer::dropEvent(QDropEvent* event) {
    if (m_overlay) {
        m_overlay->hideOverlay();
    }

    TabManager* tm = nullptr;
    QObject* obj = parent();
    while (obj) {
        tm = qobject_cast<TabManager*>(obj);
        if (tm) break;
        obj = obj->parent();
    }

    TerminalPane* targetPane = paneAt(event->pos());
    DropZone zone = calculateDropZoneForPane(targetPane, event->pos());

    if (event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-pane");
        QDataStream ds(data);
        quintptr ptrVal = 0;
        ds >> ptrVal;
        auto srcPane = reinterpret_cast<TerminalPane*>(ptrVal);
        if (srcPane) {
            TilingContainer* srcContainer = nullptr;
            QObject* p = srcPane->parent();
            while (p) {
                srcContainer = qobject_cast<TilingContainer*>(p);
                if (srcContainer) break;
                p = p->parent();
            }

            if (srcContainer == this && m_panes.size() <= 1) {
                if (tm && tm->count() > 1) {
                    int myIdx = tm->indexOf(this);
                    int targetIdx = (myIdx > 0) ? (myIdx - 1) : 1;
                    tm->clubTabs(myIdx, targetIdx, zone);
                    event->acceptProposedAction();
                    return;
                }
                event->acceptProposedAction();
                return;
            }

            if (srcContainer) {
                srcContainer->detachPane(srcPane);
            }

            if (targetPane && targetPane != srcPane) {
                Qt::Orientation orient = (zone == DropZone::Top || zone == DropZone::Bottom) ? Qt::Vertical : Qt::Horizontal;
                bool before = (zone == DropZone::Left || zone == DropZone::Top);
                splitPaneNode(targetPane, srcPane, orient, before);
            } else {
                if (targetPane == srcPane) {
                    zone = calculateDropZone(event->pos());
                }
                insertPaneAt(srcPane, m_panes.size(), zone);
            }

            if (tm) {
                int myIdx = tm->indexOf(this);
                if (myIdx >= 0) {
                    tm->updateTabHeader(myIdx);
                    tm->setCurrentIndex(myIdx);
                }
            }
            event->acceptProposedAction();
            return;
        }
    } else if (event->mimeData()->hasFormat("application/x-niceterm-tab")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-tab");
        QDataStream ds(data);
        int srcTabIndex = -1;
        quintptr ptrVal = 0;
        ds >> srcTabIndex >> ptrVal;
        auto srcContainer = qobject_cast<TilingContainer*>(reinterpret_cast<QWidget*>(ptrVal));
        if (!srcContainer) {
            event->ignore();
            return;
        }

        if (srcContainer == this) {
            if (tm && tm->count() > 1) {
                int myIdx = tm->indexOf(this);
                if (myIdx < 0) myIdx = srcTabIndex;
                int targetIdx = (myIdx > 0) ? (myIdx - 1) : 1;
                tm->clubTabs(myIdx, targetIdx, zone);
                event->acceptProposedAction();
                return;
            }
        } else if (srcContainer) {
            QList<TerminalPane*> panesToMove = srcContainer->panes();
            for (auto p : panesToMove) {
                srcContainer->detachPane(p);
                if (targetPane) {
                    Qt::Orientation orient = (zone == DropZone::Top || zone == DropZone::Bottom) ? Qt::Vertical : Qt::Horizontal;
                    bool before = (zone == DropZone::Left || zone == DropZone::Top);
                    splitPaneNode(targetPane, p, orient, before);
                    targetPane = p;
                } else {
                    insertPaneAt(p, m_panes.size(), zone);
                }
            }
            if (tm) {
                int myIdx = tm->indexOf(this);
                if (myIdx >= 0) {
                    tm->updateTabHeader(myIdx);
                    tm->setCurrentIndex(myIdx);
                }
            }
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void TilingContainer::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_overlay && m_overlay->isVisible()) {
        m_overlay->setGeometry(rect());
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
    connect(pane, &TerminalPane::detachRequested, this, &TilingContainer::detachPaneRequested);
    connect(pane, &TerminalPane::closeRequested, this, &TilingContainer::removePane);
    connect(pane, &TerminalPane::loggingStateChanged, this, [this](bool) {
        emit paneLoggingChanged();
    });
    connect(pane, &TerminalPane::textCopied, this, &TilingContainer::textCopied);
}

void TilingContainer::applyTheme() {
    for (auto pane : m_panes) {
        if (pane) {
            pane->applyTheme();
        }
    }
}

bool TilingContainer::isTabLoggingActive() const {
    for (auto pane : m_panes) {
        if (pane && pane->isTabLogging()) {
            return true;
        }
    }
    return false;
}

bool TilingContainer::startTabLogging(const QString& baseFolder) {
    if (m_panes.isEmpty()) return false;

    QString baseDir = baseFolder;
    if (baseDir.trimmed().isEmpty()) {
        baseDir = AppConfig::instance().resolveLogDirectory();
    }
    QDir().mkpath(baseDir);

    // Create a folder with tab / pane name and timestamp
    QString tabName = m_activePane ? m_activePane->config().name : "session";
    QString cleanName = tabName;
    cleanName.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    QString folderName = QString("%1_%2").arg(cleanName, QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"));

    QDir dir(baseDir);
    dir.mkpath(folderName);
    QString targetDir = dir.absoluteFilePath(folderName);

    bool anyStarted = false;
    for (auto pane : m_panes) {
        if (!pane) continue;
        QString pName = pane->config().name.isEmpty() ? "pane" : pane->config().name;
        pName.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
        QString logFileName = QString("%1.log").arg(pName);
        QString fullFilePath = targetDir + "/" + logFileName;

        QString modeStr = AppConfig::instance().resolveLogMode(pane->config().logMode);
        LogMode mode = (modeStr == "Raw") ? LogMode::Raw :
                       (modeStr == "Timestamped") ? LogMode::Timestamped : LogMode::Plain;
        bool append = AppConfig::instance().resolveLogAppend(pane->config().logAppend);

        if (pane->startTabLogging(fullFilePath, mode, append)) {
            anyStarted = true;
        }
    }

    if (anyStarted) {
        emit tabLoggingStateChanged(true);
    }
    return anyStarted;
}

void TilingContainer::stopTabLogging() {
    for (auto pane : m_panes) {
        if (pane) {
            pane->stopTabLogging();
        }
    }
    emit tabLoggingStateChanged(false);
}

static WorkspaceNode exportSplitterNode(const QSplitter* splitter, const TerminalPane* activePane) {
    WorkspaceNode node;
    node.type = "split";
    node.orientation = splitter->orientation();
    node.sizes = splitter->sizes();

    for (int i = 0; i < splitter->count(); ++i) {
        QWidget* w = splitter->widget(i);
        if (auto childSplitter = qobject_cast<QSplitter*>(w)) {
            node.children.append(exportSplitterNode(childSplitter, activePane));
        } else if (auto pane = qobject_cast<TerminalPane*>(w)) {
            WorkspaceNode paneNode;
            paneNode.type = "pane";
            paneNode.isActive = (pane == activePane);
            paneNode.session = pane->config();
            if (pane->isSftpPane() && pane->sftpWidget()) {
                QString curDir = pane->sftpWidget()->currentDirectory();
                if (!curDir.isEmpty()) {
                    paneNode.session.workingDirectory = curDir;
                }
            }
            node.children.append(paneNode);
        }
    }
    return node;
}

WorkspaceNode TilingContainer::exportLayout() const {
    if (!m_rootSplitter) {
        return WorkspaceNode();
    }
    if (m_rootSplitter->count() == 1) {
        if (auto pane = qobject_cast<TerminalPane*>(m_rootSplitter->widget(0))) {
            WorkspaceNode paneNode;
            paneNode.type = "pane";
            paneNode.isActive = (pane == m_activePane);
            paneNode.session = pane->config();
            if (pane->isSftpPane() && pane->sftpWidget()) {
                QString curDir = pane->sftpWidget()->currentDirectory();
                if (!curDir.isEmpty()) {
                    paneNode.session.workingDirectory = curDir;
                }
            }
            return paneNode;
        }
    }
    return exportSplitterNode(m_rootSplitter, m_activePane);
}

void TilingContainer::restoreLayout(const WorkspaceNode& root, bool deferSftpConnect) {
    // Clear existing panes
    for (auto p : m_panes) {
        if (p) {
            p->disconnect(this);
            p->setParent(nullptr);
            p->deleteLater();
        }
    }
    m_panes.clear();
    m_activePane = nullptr;

    while (m_rootSplitter->count() > 0) {
        QWidget* w = m_rootSplitter->widget(0);
        w->setParent(nullptr);
        w->deleteLater();
    }

    TerminalPane* activeTarget = nullptr;
    QList<QPair<QSplitter*, QList<int>>> pendingSizes;

    std::function<void(const WorkspaceNode&, QSplitter*)> buildNode =
        [&](const WorkspaceNode& node, QSplitter* targetSplitter) {
            if (node.type == "split") {
                targetSplitter->setOrientation(node.orientation);
                for (const auto& child : node.children) {
                    if (child.type == "split") {
                        auto sub = new QSplitter(child.orientation, targetSplitter);
                        sub->setChildrenCollapsible(false);
                        targetSplitter->addWidget(sub);
                        buildNode(child, sub);
                    } else {
                        bool isSftp = (child.session.protocol.compare("SFTP", Qt::CaseInsensitive) == 0);
                        auto pane = new TerminalPane(child.session, targetSplitter, !isSftp);
                        wirePaneSignals(pane);
                        m_panes.append(pane);
                        targetSplitter->addWidget(pane);
                        pane->connectSession();
                        if (pane->isSftpPane() && pane->sftpWidget()) {
                            QString targetDir = child.session.workingDirectory.isEmpty() ? QString(".") : child.session.workingDirectory;
                            if (deferSftpConnect) {
                                pane->setProperty("deferredSftpDir", targetDir);
                            } else {
                                QTimer::singleShot(100, pane->sftpWidget(), [sftp = pane->sftpWidget(), targetDir]() {
                                    sftp->navigateTo(targetDir);
                                });
                            }
                        }
                        if (child.isActive) {
                            activeTarget = pane;
                        }
                    }
                }
                if (!node.sizes.isEmpty() && node.sizes.size() == targetSplitter->count()) {
                    pendingSizes.append({targetSplitter, node.sizes});
                }
            } else {
                bool isSftp = (node.session.protocol.compare("SFTP", Qt::CaseInsensitive) == 0);
                auto pane = new TerminalPane(node.session, targetSplitter, !isSftp);
                wirePaneSignals(pane);
                m_panes.append(pane);
                targetSplitter->addWidget(pane);
                pane->connectSession();
                if (pane->isSftpPane() && pane->sftpWidget()) {
                    QString targetDir = node.session.workingDirectory.isEmpty() ? QString(".") : node.session.workingDirectory;
                    if (deferSftpConnect) {
                        pane->setProperty("deferredSftpDir", targetDir);
                    } else {
                        QTimer::singleShot(100, pane->sftpWidget(), [sftp = pane->sftpWidget(), targetDir]() {
                            sftp->navigateTo(targetDir);
                        });
                    }
                }
                if (node.isActive) {
                    activeTarget = pane;
                }
            }
        };

    buildNode(root, m_rootSplitter);
    m_tilingMethod = (m_panes.size() <= 1) ? TilingMethod::Single : TilingMethod::Custom;

    if (!m_panes.isEmpty()) {
        setActivePane(activeTarget ? activeTarget : m_panes.first());
    }
    emit paneCountChanged(m_panes.size());

    if (!pendingSizes.isEmpty()) {
        QTimer::singleShot(0, this, [pendingSizes]() {
            for (const auto& pair : pendingSizes) {
                if (pair.first) {
                    pair.first->setSizes(pair.second);
                }
            }
        });
    }
}

} // namespace NiceTerm
