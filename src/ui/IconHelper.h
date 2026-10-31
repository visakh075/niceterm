#ifndef NICETERM_ICONHELPER_H
#define NICETERM_ICONHELPER_H

#include <QIcon>
#include <QColor>
#include <QSize>

namespace NiceTerm {

class IconHelper {
public:
    static QIcon createIcon(const QString& svgData, const QColor& color = QColor(200, 200, 200), const QSize& size = QSize(16, 16));

    // Application Icons
    static QIcon newTabIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon splitVerticalIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon splitHorizontalIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon duplicateIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon layoutIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon singlePaneIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon grid2x2Icon(const QColor& color = QColor(200, 200, 200));
    static QIcon onePlusTwoIcon(const QColor& color = QColor(200, 200, 200));

    static QIcon folderIcon(const QColor& color = QColor(220, 180, 80));
    static QIcon folderOpenIcon(const QColor& color = QColor(230, 195, 95));
    static QIcon sshIcon(const QColor& color = QColor(100, 180, 245));
    static QIcon serialIcon(const QColor& color = QColor(130, 210, 140));
    static QIcon mockIcon(const QColor& color = QColor(200, 140, 230));

    static QIcon searchIcon(const QColor& color = QColor(150, 150, 150));
    static QIcon plusIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon closeIcon(const QColor& color = QColor(180, 180, 180));
    static QIcon logIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon logActiveIcon();
    static QIcon sidebarIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon refreshIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon editIcon(const QColor& color = QColor(200, 200, 200));
    static QIcon trashIcon(const QColor& color = QColor(230, 90, 90));
    static QIcon moreIcon(const QColor& color = QColor(200, 200, 200));
};

} // namespace NiceTerm

#endif // NICETERM_ICONHELPER_H

