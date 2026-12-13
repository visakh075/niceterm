#include "IconHelper.h"
#include "Theme.h"
#include <QSvgRenderer>
#include <QPixmap>
#include <QPainter>
#include <QByteArray>

namespace NiceTerm {

QColor IconHelper::resolveColor(const QColor& color, bool isMuted) {
    if (color.isValid() &&
        color != QColor(200, 200, 200) &&
        color != QColor(190, 190, 190) &&
        color != QColor(180, 180, 180) &&
        color != QColor(170, 170, 170) &&
        color != QColor(150, 150, 150) &&
        color != QColor(130, 130, 130)) {
        return color;
    }
    return isMuted ? Theme::defaultIconColorMuted() : Theme::defaultIconColor();
}

QIcon IconHelper::createIcon(const QString& svgTemplate, const QColor& color, const QSize& size) {
    QColor effectiveColor = color.isValid() ? color : Theme::defaultIconColor();
    QString svgStr = svgTemplate;
    svgStr.replace("currentColor", effectiveColor.name(QColor::HexRgb));

    QByteArray svgBytes = svgStr.toUtf8();
    QSvgRenderer renderer(svgBytes);

    QIcon icon;
    // Render at multiple resolutions for high-DPI crispness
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

    // Add active (hovered) state with theme-adaptive contrast
    QColor activeColor;
    if (Theme::isDarkTheme()) {
        activeColor = (effectiveColor.lightness() < 240) ? QColor(255, 255, 255) : effectiveColor;
    } else {
        // High contrast hover on light surfaces
        activeColor = Theme::colors().accentBlueDark.isEmpty() ? QColor(20, 20, 20) : QColor(Theme::colors().accentBlueDark);
    }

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

    // Add selected state with crisp high-contrast white for selected items
    QColor selectedColor(255, 255, 255);
    QString selectedSvg = svgTemplate;
    selectedSvg.replace("currentColor", selectedColor.name(QColor::HexRgb));
    QSvgRenderer selectedRenderer(selectedSvg.toUtf8());

    for (int s : scales) {
        QSize renderSize = size * s;
        QPixmap selectedPix(renderSize);
        selectedPix.fill(Qt::transparent);

        QPainter painter(&selectedPix);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        selectedRenderer.render(&painter);
        painter.end();

        selectedPix.setDevicePixelRatio(s);
        icon.addPixmap(selectedPix, QIcon::Selected);
    }

    // Add disabled state with muted alpha
    QColor disabledColor = effectiveColor;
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

QIcon IconHelper::appIcon() {
    QIcon icon;
    icon.addFile(":/icons/niceterm-16.png", QSize(16, 16));
    icon.addFile(":/icons/niceterm-32.png", QSize(32, 32));
    icon.addFile(":/icons/niceterm-48.png", QSize(48, 48));
    icon.addFile(":/icons/niceterm-64.png", QSize(64, 64));
    icon.addFile(":/icons/niceterm-128.png", QSize(128, 128));
    icon.addFile(":/icons/niceterm-256.png", QSize(256, 256));
    icon.addFile(":/icons/niceterm.png", QSize(512, 512));
    icon.addFile(":/icons/niceterm.svg");
    return icon;
}

QIcon IconHelper::newTabIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/></svg>)", resolveColor(color));
}

QIcon IconHelper::splitVerticalIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/></svg>)", resolveColor(color));
}

QIcon IconHelper::splitHorizontalIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="3" y1="12" x2="21" y2="12"/></svg>)", resolveColor(color));
}

QIcon IconHelper::duplicateIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="8" y="8" width="13" height="13" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/></svg>)", resolveColor(color));
}

QIcon IconHelper::layoutIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="8" height="8" rx="1"/><rect x="13" y="3" width="8" height="8" rx="1"/><rect x="13" y="13" width="8" height="8" rx="1"/><rect x="3" y="13" width="8" height="8" rx="1"/></svg>)", resolveColor(color));
}

QIcon IconHelper::singlePaneIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/></svg>)", resolveColor(color));
}

QIcon IconHelper::grid2x2Icon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/><line x1="3" y1="12" x2="21" y2="12"/></svg>)", resolveColor(color));
}

QIcon IconHelper::onePlusTwoIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="12" y1="3" x2="12" y2="21"/><line x1="12" y1="12" x2="21" y2="12"/></svg>)", resolveColor(color));
}

QIcon IconHelper::folderIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(220, 180, 80) : QColor(180, 130, 20);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></svg>)", c);
}

QIcon IconHelper::folderOpenIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(230, 195, 95) : QColor(190, 140, 25);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M5 19h14a2 2 0 0 0 2-1.6l1.6-8A2 2 0 0 0 20.6 7H4.4a2 2 0 0 0-2 2.4l1.6 8A2 2 0 0 0 5 19z"/><path d="M4 7V4a1 1 0 0 1 1-1h5l2 2h7a1 1 0 0 1 1 1v1"/></svg>)", c);
}

QIcon IconHelper::fileIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/></svg>)", resolveColor(color));
}

QIcon IconHelper::linkIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71"/><path d="M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71"/></svg>)", resolveColor(color));
}

QIcon IconHelper::sftpIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M7 16V4M7 4L3 8M7 4L11 8M17 8V20M17 20L21 16M17 20L13 16"/></svg>)", resolveColor(color));
}

QIcon IconHelper::uploadIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="17 8 12 3 7 8"/><line x1="12" y1="3" x2="12" y2="15"/></svg>)", resolveColor(color));
}

QIcon IconHelper::downloadIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>)", resolveColor(color));
}

QIcon IconHelper::sshIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(100, 180, 245) : QColor(37, 99, 235);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="2" y="3" width="20" height="8" rx="2"/><rect x="2" y="13" width="20" height="8" rx="2"/><circle cx="6" cy="7" r="1" fill="currentColor"/><circle cx="6" cy="17" r="1" fill="currentColor"/><line x1="10" y1="7" x2="18" y2="7"/><line x1="10" y1="17" x2="18" y2="17"/></svg>)", c);
}

QIcon IconHelper::serialIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(130, 210, 140) : QColor(22, 163, 74);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="4" y="4" width="16" height="16" rx="2"/><circle cx="8" cy="9" r="1.5" fill="currentColor"/><circle cx="16" cy="9" r="1.5" fill="currentColor"/><circle cx="12" cy="15" r="1.5" fill="currentColor"/></svg>)", c);
}

QIcon IconHelper::localIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(245, 180, 80) : QColor(217, 119, 6);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="4 17 10 11 4 5"/><line x1="12" y1="19" x2="20" y2="19"/></svg>)", c);
}

QIcon IconHelper::mockIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(200, 140, 230) : QColor(147, 51, 234);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="2" y="3" width="20" height="14" rx="2"/><line x1="8" y1="21" x2="16" y2="21"/><line x1="12" y1="17" x2="12" y2="21"/></svg>)", c);
}

QIcon IconHelper::searchIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="11" cy="11" r="8"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></svg>)", resolveColor(color, true));
}

QIcon IconHelper::plusIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/></svg>)", resolveColor(color));
}

QIcon IconHelper::closeIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><line x1="18" y1="6" x2="6" y2="18"/><line x1="6" y1="6" x2="18" y2="18"/></svg>)", resolveColor(color));
}

QIcon IconHelper::logIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="7"/><circle cx="12" cy="12" r="3" fill="currentColor"/></svg>)", resolveColor(color));
}

QIcon IconHelper::logActiveIcon() {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="#ef4444" stroke="#ef4444" stroke-width="2"><circle cx="12" cy="12" r="7"/></svg>)", QColor(239, 68, 68));
}

QIcon IconHelper::sidebarIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2"/><line x1="9" y1="3" x2="9" y2="21"/></svg>)", resolveColor(color));
}

QIcon IconHelper::refreshIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="23 4 23 10 17 10"/><path d="M20.49 15a9 9 0 1 1-2.12-9.36L23 10"/></svg>)", resolveColor(color));
}

QIcon IconHelper::editIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 20h9"/><path d="M16.5 3.5a2.121 2.121 0 0 1 3 3L7 19l-4 1 1-4L16.5 3.5z"/></svg>)", resolveColor(color));
}

QIcon IconHelper::trashIcon(const QColor& color) {
    QColor c = color;
    if (!c.isValid()) {
        if (Theme::colors().iconTheme.trimmed().toLower() == "monochrome") {
            c = Theme::defaultIconColor();
        } else {
            c = Theme::isDarkTheme() ? QColor(230, 90, 90) : QColor(220, 38, 38);
        }
    }
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="3 6 5 6 21 6"/><path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6m3 0V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/></svg>)", c);
}

QIcon IconHelper::moreIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="5" r="1.5" fill="currentColor"/><circle cx="12" cy="12" r="1.5" fill="currentColor"/><circle cx="12" cy="19" r="1.5" fill="currentColor"/></svg>)", resolveColor(color));
}

QIcon IconHelper::settingsIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 0 1 0 2.83 2 2 0 0 1-2.83 0l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-2 2 2 2 0 0 1-2-2v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 0 1-2.83 0 2 2 0 0 1 0-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1-2-2 2 2 0 0 1 2-2h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 0 1 0-2.83 2 2 0 0 1 2.83 0l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 2-2 2 2 0 0 1 2 2v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 0 1 2.83 0 2 2 0 0 1 0 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 2 2 2 2 0 0 1-2 2h-.09a1.65 1.65 0 0 0-1.51 1z"/></svg>)", resolveColor(color));
}

QIcon IconHelper::lockIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="11" width="18" height="11" rx="2" ry="2"/><path d="M7 11V7a5 5 0 0 1 10 0v4"/></svg>)", resolveColor(color));
}

QIcon IconHelper::eyeIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/></svg>)", resolveColor(color));
}

QIcon IconHelper::checkIcon(const QColor& color) {
    return createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polyline points="20 6 9 17 4 12"/></svg>)", resolveColor(color));
}

} // namespace NiceTerm
