#include "DropOverlayWidget.h"
#include "Theme.h"
#include <QPainter>
#include <QColor>

namespace NiceTerm {

DropOverlayWidget::DropOverlayWidget(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();
}

void DropOverlayWidget::setTargetRect(const QRect& rect) {
    m_targetRect = rect;
    if (parentWidget()) {
        setGeometry(parentWidget()->rect());
    }
    show();
    raise();
    update();
}

void DropOverlayWidget::hideOverlay() {
    m_targetRect = QRect();
    hide();
}

void DropOverlayWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    if (m_targetRect.isEmpty()) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor fill = Theme::colors().accentBlue;
    fill.setAlpha(60);

    QColor border = Theme::colors().borderFocus;
    border.setAlpha(200);

    p.setPen(QPen(border, 2));
    p.setBrush(fill);

    QRect r = m_targetRect.adjusted(3, 3, -3, -3);
    p.drawRoundedRect(r, 6, 6);
}

} // namespace NiceTerm
