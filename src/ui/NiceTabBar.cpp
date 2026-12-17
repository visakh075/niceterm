#include "NiceTabBar.h"
#include "TerminalPane.h"
#include "TilingContainer.h"
#include "Theme.h"
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDrag>
#include <QApplication>
#include <QPainter>
#include <QDataStream>
#include <QTabWidget>
#include <cmath>

namespace NiceTerm {

NiceTabBar::NiceTabBar(QWidget* parent)
    : QTabBar(parent)
{
    setAcceptDrops(true);
    setMovable(true);
}

void NiceTabBar::startTabDrag(int tabIndex, const QPoint& hotSpot) {
    auto tabWidget = qobject_cast<QTabWidget*>(parentWidget());
    if (!tabWidget || tabIndex < 0 || tabIndex >= tabWidget->count()) return;

    auto container = tabWidget->widget(tabIndex);

    auto drag = new QDrag(this);
    auto mime = new QMimeData;
    QByteArray data;
    QDataStream ds(&data, QIODevice::WriteOnly);
    ds << tabIndex << reinterpret_cast<quintptr>(container);
    mime->setData("application/x-niceterm-tab", data);
    drag->setMimeData(mime);

    QRect tr = tabRect(tabIndex);
    if (tr.isValid() && !tr.isEmpty()) {
        QPixmap pixmap(tr.size());
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(Theme::colors().bgElevated));
        p.setPen(QColor(Theme::colors().borderFocus));
        p.drawRoundedRect(pixmap.rect().adjusted(1, 1, -1, -1), 4, 4);

        QIcon icon = tabIcon(tabIndex);
        int textX = 8;
        if (!icon.isNull()) {
            icon.paint(&p, QRect(8, (pixmap.height() - 16) / 2, 16, 16));
            textX += 20;
        }
        p.setPen(QColor(Theme::colors().textPrimary));
        p.drawText(QRect(textX, 0, pixmap.width() - textX - 8, pixmap.height()),
                   Qt::AlignVCenter | Qt::AlignLeft, tabText(tabIndex));

        drag->setPixmap(pixmap);
        QPoint hs = hotSpot;
        if (hs.x() < 0 || hs.x() > pixmap.width() || hs.y() < 0 || hs.y() > pixmap.height()) {
            hs = QPoint(pixmap.width() / 2, pixmap.height() / 2);
        }
        drag->setHotSpot(hs);
    }

    drag->exec(Qt::MoveAction);
}

void NiceTabBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_dragTabIndex = tabAt(event->pos());
        m_dragInitiated = false;
    }
    QTabBar::mousePressEvent(event);
}

void NiceTabBar::mouseMoveEvent(QMouseEvent* event) {
    if ((event->buttons() & Qt::LeftButton) && m_dragTabIndex >= 0 && !m_dragInitiated) {
        int dist = (event->pos() - m_dragStartPos).manhattanLength();

        if (dist >= QApplication::startDragDistance()) {
            m_dragInitiated = true;
            QRect tr = tabRect(m_dragTabIndex);
            QPoint hotSpot = event->pos() - tr.topLeft();

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            QMouseEvent releaseEv(QEvent::MouseButtonRelease, event->position(), event->globalPosition(),
                                  Qt::LeftButton, Qt::NoButton, event->modifiers());
#else
            QMouseEvent releaseEv(QEvent::MouseButtonRelease, event->localPos(), event->windowPos(),
                                  event->screenPos(), Qt::LeftButton, Qt::NoButton, event->modifiers());
#endif
            QTabBar::mouseReleaseEvent(&releaseEv);

            startTabDrag(m_dragTabIndex, hotSpot);
            m_dragTabIndex = -1;
            m_dragStartPos = QPoint();
            return;
        }
    }
    QTabBar::mouseMoveEvent(event);
}

void NiceTabBar::mouseReleaseEvent(QMouseEvent* event) {
    m_dragTabIndex = -1;
    m_dragStartPos = QPoint();
    m_dragInitiated = false;
    QTabBar::mouseReleaseEvent(event);
}

void NiceTabBar::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-tab") ||
        event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void NiceTabBar::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasFormat("application/x-niceterm-tab") ||
        event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        event->acceptProposedAction();

        int hoverTab = tabAt(event->pos());
        auto tabWidget = qobject_cast<QTabWidget*>(parentWidget());
        if (tabWidget && hoverTab >= 0 && hoverTab != tabWidget->currentIndex()) {
            tabWidget->setCurrentIndex(hoverTab);
        }
    } else {
        event->ignore();
    }
}

void NiceTabBar::dropEvent(QDropEvent* event) {
    int targetTab = tabAt(event->pos());

    if (event->mimeData()->hasFormat("application/x-niceterm-tab")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-tab");
        QDataStream ds(data);
        int srcTabIndex = -1;
        quintptr ptrVal = 0;
        ds >> srcTabIndex >> ptrVal;

        if (targetTab >= 0 && srcTabIndex >= 0 && srcTabIndex != targetTab) {
            QRect tr = tabRect(targetTab);
            int localX = event->pos().x() - tr.left();
            bool isEdge = (localX < 14 || localX > tr.width() - 14);

            bool canClub = false;
            if (auto tw = qobject_cast<QTabWidget*>(parentWidget())) {
                canClub = qobject_cast<TilingContainer*>(tw->widget(srcTabIndex)) &&
                          qobject_cast<TilingContainer*>(tw->widget(targetTab));
            }
            if (isEdge || !canClub) {
                moveTab(srcTabIndex, targetTab);
            } else {
                emit tabClubRequested(srcTabIndex, targetTab);
            }
            event->acceptProposedAction();
            return;
        } else if (targetTab < 0 && srcTabIndex >= 0) {
            // Dragged beyond last tab: move to end
            moveTab(srcTabIndex, count() - 1);
            event->acceptProposedAction();
            return;
        }
    } else if (event->mimeData()->hasFormat("application/x-niceterm-pane")) {
        QByteArray data = event->mimeData()->data("application/x-niceterm-pane");
        QDataStream ds(data);
        quintptr ptrVal = 0;
        ds >> ptrVal;
        auto pane = reinterpret_cast<TerminalPane*>(ptrVal);
        if (pane) {
            if (targetTab >= 0) {
                emit paneDropOnTabRequested(pane, targetTab);
            } else {
                emit paneDropOnNewTabRequested(pane);
            }
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

} // namespace NiceTerm
