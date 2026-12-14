#ifndef NICETERM_TERMINALWIDGET_H
#define NICETERM_TERMINALWIDGET_H

#include <QWidget>
#include <QScrollBar>
#include <QTimer>
#include "VtParser.h"
#include "../core/SessionConfig.h"

namespace NiceTerm {

struct BufferCoord {
    int col = 0;
    int line = 0; // absolute line index: 0 .. (scrollbackCount + rows - 1)

    bool operator==(const BufferCoord& o) const { return col == o.col && line == o.line; }
    bool operator!=(const BufferCoord& o) const { return !(*this == o); }
    bool operator<(const BufferCoord& o) const {
        return (line < o.line) || (line == o.line && col < o.col);
    }
    bool operator<=(const BufferCoord& o) const {
        return (*this < o) || (*this == o);
    }
};

enum class SelectionMode {
    Character,
    Word,
    Line,
    Rectangular
};

class TerminalWidget : public QWidget {
    Q_OBJECT
public:
    explicit TerminalWidget(QWidget* parent = nullptr);

    void applyConfig(const SessionConfig& config);
    void applyThemeFont();
    void applyTheme();
    void setTerminalFont(const QString& family, int size);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    int currentFontSize() const { return m_font.pointSize(); }
    QString currentFontFamily() const { return m_font.family(); }
    SessionConfig config() const { return m_config; }
    VtParser* parser() { return &m_parser; }

    void appendData(const QByteArray& data);
    void copySelectionToClipboard(bool clean = false);
    void copyVisibleScreenToClipboard();
    void copyScrollbackBufferToClipboard();
    void pasteFromClipboard();
    void selectAll();
    void clearSelection();
    bool hasSelection() const { return m_hasSelection; }
    QString getSelectedText(bool clean = false) const;
    QString getVisibleScreenText(bool clean = true) const;
    QString getAllScrollbackText(bool clean = true) const;
    void clearScreen();
    void clearScrollback();

    int terminalRows() const { return m_parser.rows(); }
    int terminalCols() const { return m_parser.cols(); }

    bool shouldSendToTerminal(QKeyEvent* event) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void sendData(const QByteArray& data);
    void terminalResized(int rows, int cols);
    void titleChanged(const QString& title);
    void currentDirectoryChanged(const QString& path);
    void textCopied(const QString& summary);
    void contextMenuRequested(QMenu* menu);

protected:
    bool event(QEvent* event) override;
    bool focusNextPrevChild(bool next) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private slots:
    void onBlinkTimeout();
    void onScrollValueChanged(int value);
    void onRenderTimerTimeout();

private:
    void updateFontMetrics();
    void recalculateGrid();
    void updateScrollBar();
    QPoint pixelToCell(const QPoint& pt) const;
    BufferCoord pixelToBufferCoord(const QPoint& pt) const;
    const TerminalLine* getLineAt(int absoluteLine) const;
    void findWordBoundaries(const BufferCoord& pos, BufferCoord& start, BufferCoord& end) const;
    void findLineBoundaries(int line, BufferCoord& start, BufferCoord& end) const;
    QByteArray encodeMouseEvent(int button, bool isRelease, bool isMotion, const QPoint& cell, Qt::KeyboardModifiers modifiers);
    int mouseButtonCode(Qt::MouseButton btn) const;

    SessionConfig m_config;
    VtParser m_parser;
    QScrollBar* m_scrollBar = nullptr;
    QTimer* m_blinkTimer = nullptr;
    QTimer* m_renderTimer = nullptr;
    bool m_screenDirty = false;

    QFont m_font;
    QFont m_fontNormal;
    QFont m_fontBold;
    QFont m_fontItalic;
    QFont m_fontBoldItalic;
    qreal m_cellWidth = 8.0;
    qreal m_cellHeight = 16.0;
    qreal m_ascent = 12.0;

    bool m_cursorBlinkState = true;
    bool m_cursorBlinkEnabled = true;
    QString m_cursorShape = "Block"; // "Block", "Underline", "Bar"
    bool m_autoCopy = true;

    // Selection tracking
    bool m_hasSelection = false;
    bool m_isSelecting = false;
    SelectionMode m_selectionMode = SelectionMode::Character;
    BufferCoord m_selectionStart;
    BufferCoord m_selectionEnd;
    BufferCoord m_dragAnchorStart;
    BufferCoord m_dragAnchorEnd;

    // Multi-click detection
    int m_clickCount = 0;
    qint64 m_lastClickTime = 0;
    QPoint m_lastClickPos;

    int m_scrollOffset = 0; // 0 = at bottom (live screen)
    int m_scrollRemainder = 0;
    int m_mouseWheelRemainder = 0;
    int m_zoomRemainder = 0;

    // Mouse Tracking state
    QPoint m_lastReportedCell = QPoint(-1, -1);
    Qt::MouseButton m_pressedMouseButton = Qt::NoButton;
};

} // namespace NiceTerm

#endif // NICETERM_TERMINALWIDGET_H

