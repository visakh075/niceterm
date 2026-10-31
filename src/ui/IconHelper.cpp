#include "IconHelper.h"
#include <QSvgRenderer>
#include <QPixmap>
#include <QPainter>
#include <QByteArray>

namespace NiceTerm {

QIcon IconHelper::createIcon(const QString& svgTemplate, const QColor& color, const QSize& size) {
    QString svgStr = svgTemplate;
    svgStr.replace("currentColor", color.name(QColor::HexRgb));

    QByteArray svgBytes = svgStr.toUtf8();
    QSvgRenderer renderer(svgBytes);

    QIcon icon;
    // Render at multiple resolutions for high-DPI
    const int scales[] = {1, 2, 3};
    for (int s : scales) {
        QSize renderSize = size * s;
        QPixmap pixmap(renderSize);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        renderer.render(&painter);
        painter.end();

        pixmap.setDevicePixelRatio(s);
        icon.addPixmap(pixmap, QIcon::Normal);
    }

    // Add active (hovered) state with bright high contrast
    QColor activeColor = (color.lightness() < 240) ? QColor(255, 255, 255) : color;
    QString activeSvg = svgTemplate;
    activeSvg.replace("currentColor", activeColor.name(QColor::HexRgb));
    QSvgRenderer activeRenderer(activeSvg.toUtf8());

    for (int s : scales) {
        QSize renderSize = size * s;
        QPixmap activePix(renderSize);
        activePix.fill(Qt::transparent);

        QPainter painter(&activePix);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        activeRenderer.render(&painter);
        painter.end();

        activePix.setDevicePixelRatio(s);
        icon.addPixmap(activePix, QIcon::Active);
    }

    // Add disabled state with muted alpha
    QColor disabledColor = color;
    disabledColor.setAlpha(80);
    QString disabledSvg = svgTemplate;
    disabledSvg.replace("currentColor", disabledColor.name(QColor::HexRgb));
    QSvgRenderer disabledRenderer(disabledSvg.toUtf8());

    QPixmap disabledPix(size);
    disabledPix.fill(Qt::transparent);
    QPainter disPainter(&disabledPix);
    disPainter.setRenderHint(QPainter::Antialiasing);
    disabledRenderer.render(&disPainter);
    disPainter.end();
    icon.addPixmap(disabledPix, QIcon::Disabled);

    return icon;
}

QIcon IconHelper::newTabIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/></svg>)", color);
}

QIcon IconHelper::splitVerticalIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/></svg>)", color);
}

QIcon IconHelper::splitHorizontalIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="3" y1="12" x2="21" y2="12"/></svg>)", color);
}

QIcon IconHelper::duplicateIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="8" y="8" width="13" height="13" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/></svg>)", color);
}

QIcon IconHelper::layoutIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="8" height="8" rx="1"/><rect x="13" y="3" width="8" height="8" rx="1"/><rect x="13" y="13" width="8" height="8" rx="1"/><rect x="3" y="13" width="8" height="8" rx="1"/></svg>)", color);
}

QIcon IconHelper::singlePaneIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/></svg>)", color);
}

QIcon IconHelper::grid2x2Icon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/><line x1="3" y1="12" x2="21" y2="12"/></svg>)", color);
}

QIcon IconHelper::onePlusTwoIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/><line x1="12" y1="12" x2="21" y2="12"/></svg>)", color);
}

QIcon IconHelper::folderIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></svg>)", color);
}

QIcon IconHelper::folderOpenIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M5 19h14a2 2 0 0 0 2-1.6l1.6-8A2 2 0 0 0 20.6 7H4.4a2 2 0 0 0-2 2.4l1.6 8A2 2 0 0 0 5 19z"/><path d="M4 7V4a1 1 0 0 1 1-1h5l2 2h7a1 1 0 0 1 1 1v1"/></svg>)", color);
}

QIcon IconHelper::sshIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="4 17 10 11 4 5"/><line x1="12" y1="19" x2="20" y2="19"/></svg>)", color);
}

QIcon IconHelper::serialIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="4" y="4" width="16" height="16" rx="2"/><circle cx="8" cy="9" r="1.5" fill="currentColor"/><circle cx="16" cy="9" r="1.5" fill="currentColor"/><circle cx="12" cy="15" r="1.5" fill="currentColor"/></svg>)", color);
}

QIcon IconHelper::mockIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="2" y="3" width="20" height="14" rx="2"/><line x1="8" y1="21" x2="16" y2="21"/><line x1="12" y1="17" x2="12" y2="21"/></svg>)", color);
}

QIcon IconHelper::searchIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="11" cy="11" r="8"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></svg>)", color);
}

QIcon IconHelper::plusIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/></svg>)", color);
}

QIcon IconHelper::closeIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><line x1="18" y1="6" x2="6" y2="18"/><line x1="6" y1="6" x2="18" y2="18"/></svg>)", color);
}

QIcon IconHelper::logIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="7"/><circle cx="12" cy="12" r="3" fill="currentColor"/></svg>)", color);
}

QIcon IconHelper::logActiveIcon() {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="#ef4444" stroke="#ef4444" stroke-width="2"><circle cx="12" cy="12" r="7"/></svg>)", QColor(239, 68, 68));
}

QIcon IconHelper::sidebarIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="9" y1="3" x2="9" y2="21"/></svg>)", color);
}

QIcon IconHelper::refreshIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="23 4 23 10 17 10"/><path d="M20.49 15a9 9 0 1 1-2.12-9.36L23 10"/></svg>)", color);
}

QIcon IconHelper::editIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 20h9"/><path d="M16.5 3.5a2.121 2.121 0 0 1 3 3L7 19l-4 1 1-4L16.5 3.5z"/></svg>)", color);
}

QIcon IconHelper::trashIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="3 6 5 6 21 6"/><path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6m3 0V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/></svg>)", color);
}

QIcon IconHelper::moreIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="5" r="1.5" fill="currentColor"/><circle cx="12" cy="12" r="1.5" fill="currentColor"/><circle cx="12" cy="19" r="1.5" fill="currentColor"/></svg>)", color);
}

} // namespace NiceTerm

