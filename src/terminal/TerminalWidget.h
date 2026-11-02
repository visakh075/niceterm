#ifndef NICETERM_TERMINALWIDGET_H
#define NICETERM_TERMINALWIDGET_H

#include <QWidget>
#include <QScrollBar>
#include <QTimer>
#include "VtParser.h"
#include "../core/SessionConfig.h"

namespace NiceTerm {

class TerminalWidget : public QWidget {
    Q_OBJECT
public:
    explicit TerminalWidget(QWidget* parent = nullptr);

    void applyConfig(const SessionConfig& config);
    void applyThemeFont();
    void setTerminalFont(const QString& family, int size);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    int currentFontSize() const { return m_font.pointSize(); }
    QString currentFontFamily() const { return m_font.family(); }
    SessionConfig config() const { return m_config; }
    VtParser* parser() { return &m_parser; }

    void appendData(const QByteArray& data);
    void copySelectionToClipboard();
    void pasteFromClipboard();
    void selectAll();
    void clearScreen();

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

protected:
    bool event(QEvent* event) override;
    bool focusNextPrevChild(bool next) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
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
    QString getSelectedText() const;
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
    QPoint m_selectionStart; // (col, absoluteLine)
    QPoint m_selectionEnd;   // (col, absoluteLine)

    int m_scrollOffset = 0; // 0 = at bottom (live screen)

    // Mouse Tracking state
    QPoint m_lastReportedCell = QPoint(-1, -1);
    Qt::MouseButton m_pressedMouseButton = Qt::NoButton;
};

} // namespace NiceTerm

#endif // NICETERM_TERMINALWIDGET_H

