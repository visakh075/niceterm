#ifndef NICETERM_ICONHELPER_H
#define NICETERM_ICONHELPER_H

#include <QIcon>
#include <QColor>
#include <QSize>

namespace NiceTerm {

class IconHelper {
public:
    static QColor resolveColor(const QColor& color = QColor(), bool isMuted = false);
    static QIcon createIcon(const QString& svgData, const QColor& color = QColor(), const QSize& size = QSize(16, 16));

    // Application Icons
    static QIcon appIcon();
    static QIcon newTabIcon(const QColor& color = QColor());
    static QIcon splitVerticalIcon(const QColor& color = QColor());
    static QIcon splitHorizontalIcon(const QColor& color = QColor());
    static QIcon duplicateIcon(const QColor& color = QColor());
    static QIcon layoutIcon(const QColor& color = QColor());
    static QIcon singlePaneIcon(const QColor& color = QColor());
    static QIcon grid2x2Icon(const QColor& color = QColor());
    static QIcon onePlusTwoIcon(const QColor& color = QColor());

    static QIcon folderIcon(const QColor& color = QColor());
    static QIcon folderOpenIcon(const QColor& color = QColor());
    static QIcon fileIcon(const QColor& color = QColor());
    static QIcon linkIcon(const QColor& color = QColor());
    static QIcon sftpIcon(const QColor& color = QColor());
    static QIcon uploadIcon(const QColor& color = QColor());
    static QIcon downloadIcon(const QColor& color = QColor());
    static QIcon sshIcon(const QColor& color = QColor());
    static QIcon serialIcon(const QColor& color = QColor());
    static QIcon localIcon(const QColor& color = QColor());
    static QIcon mockIcon(const QColor& color = QColor());

    static QIcon searchIcon(const QColor& color = QColor());
    static QIcon plusIcon(const QColor& color = QColor());
    static QIcon closeIcon(const QColor& color = QColor());
    static QIcon logIcon(const QColor& color = QColor());
    static QIcon logActiveIcon();
    static QIcon sidebarIcon(const QColor& color = QColor());
    static QIcon refreshIcon(const QColor& color = QColor());
    static QIcon editIcon(const QColor& color = QColor());
    static QIcon trashIcon(const QColor& color = QColor());
    static QIcon moreIcon(const QColor& color = QColor());
    static QIcon settingsIcon(const QColor& color = QColor());
    static QIcon lockIcon(const QColor& color = QColor());
    static QIcon eyeIcon(const QColor& color = QColor());
    static QIcon checkIcon(const QColor& color = QColor());
};

} // namespace NiceTerm

#endif // NICETERM_ICONHELPER_H
