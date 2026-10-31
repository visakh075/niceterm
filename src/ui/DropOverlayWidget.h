#ifndef NICETERM_DROPOVERLAYWIDGET_H
#define NICETERM_DROPOVERLAYWIDGET_H

#include <QWidget>
#include <QRect>

namespace NiceTerm {

class DropOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit DropOverlayWidget(QWidget* parent = nullptr);

    void setTargetRect(const QRect& rect);
    void hideOverlay();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QRect m_targetRect;
};

} // namespace NiceTerm

#endif // NICETERM_DROPOVERLAYWIDGET_H

