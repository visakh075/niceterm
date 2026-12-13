#include "TerminalWidget.h"
#include "ui/Theme.h"
#include "ui/IconHelper.h"
#include "ui/TerminalPane.h"
#include "../core/AppConfig.h"
#include <QPainter>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QClipboard>
#include <QApplication>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>
#include <QDateTime>
#include <cmath>

namespace NiceTerm {

TerminalWidget::TerminalWidget(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_InputMethodEnabled, true);

    m_font = Theme::defaultTerminalFont();
    m_font.setStyleHint(QFont::Monospace);
    updateFontMetrics();

    m_scrollBar = new QScrollBar(Qt::Vertical, this);
    m_scrollBar->setRange(0, 0);
    connect(m_scrollBar, &QScrollBar::valueChanged, this, &TerminalWidget::onScrollValueChanged);

    m_blinkTimer = new QTimer(this);
    m_blinkTimer->setInterval(500);
    connect(m_blinkTimer, &QTimer::timeout, this, &TerminalWidget::onBlinkTimeout);
    m_blinkTimer->start();

    // 60 FPS Cooldown Repaint Throttle (16ms)
    m_renderTimer = new QTimer(this);
    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(16);
    connect(m_renderTimer, &QTimer::timeout, this, &TerminalWidget::onRenderTimerTimeout);

    connect(&m_parser, &VtParser::screenUpdated, this, [this]() {
        if (!m_renderTimer->isActive()) {
            // Interactive update (typing, shell prompt): update immediately with 0ms latency
            m_screenDirty = false;
            updateScrollBar();
            update();
            m_renderTimer->start(); // 16ms cooldown
        } else {
            // High-throughput streaming output: defer repaint to frame tick
            m_screenDirty = true;
        }
    });
    connect(&m_parser, &VtParser::responseRequired, this, &TerminalWidget::sendData);
    connect(&m_parser, &VtParser::titleChanged, this, &TerminalWidget::titleChanged);
    connect(&m_parser, &VtParser::currentDirectoryChanged, this, &TerminalWidget::currentDirectoryChanged);
    connect(&m_parser, &VtParser::cursorStyleChanged, this, [this](const QString& shape, bool blink) {
        if (!shape.isEmpty()) {
            m_cursorShape = shape;
        }
        m_cursorBlinkEnabled = blink;
        if (!m_renderTimer->isActive()) {
            m_screenDirty = false;
            update();
            m_renderTimer->start();
        } else {
            m_screenDirty = true;
        }
    });
    connect(&m_parser, &VtParser::clipboardWriteRequested, this, [this](const QString& text) {
        auto cb = QApplication::clipboard();
        cb->setText(text, QClipboard::Clipboard);
        if (cb->supportsSelection()) {
            cb->setText(text, QClipboard::Selection);
        }
        emit textCopied("Copied remote payload to clipboard (OSC 52)");
    });
    connect(&m_parser, &VtParser::mouseTrackingChanged, this, [this](NiceTerm::MouseTrackingMode mode) {
        setMouseTracking(mode == MouseTrackingMode::AnyEvent);
        m_lastReportedCell = QPoint(-1, -1);
    });
}

void TerminalWidget::onRenderTimerTimeout() {
    if (m_screenDirty) {
        m_screenDirty = false;
        updateScrollBar();
        update();
        m_renderTimer->start(); // Continue 60 FPS cooldown while data is streaming
    }
}

void TerminalWidget::applyConfig(const SessionConfig& config) {
    m_config = config;

    QString fontFam = config.fontFamily.trimmed();
    int fontSize = config.fontSize;

    // If config has no explicit custom font or uses generic default "monospace",
    // resolve from Theme or AppConfig
    if (fontFam.isEmpty() || fontFam.compare("monospace", Qt::CaseInsensitive) == 0) {
        if (!Theme::colors().terminalFontFamily.isEmpty() &&
            Theme::colors().terminalFontFamily.compare("monospace", Qt::CaseInsensitive) != 0) {
            fontFam = Theme::colors().terminalFontFamily;
        } else if (!AppConfig::instance().font.terminalFontFamily.isEmpty() &&
                   AppConfig::instance().font.terminalFontFamily.compare("monospace", Qt::CaseInsensitive) != 0) {
            fontFam = AppConfig::instance().font.terminalFontFamily;
        } else if (!Theme::colors().terminalFontFamily.isEmpty()) {
            fontFam = Theme::colors().terminalFontFamily;
        } else if (!AppConfig::instance().font.terminalFontFamily.isEmpty()) {
            fontFam = AppConfig::instance().font.terminalFontFamily;
        } else {
            fontFam = "Monospace";
        }
    }
    if (fontSize <= 0) {
        if (Theme::colors().terminalFontSize > 0) {
            fontSize = Theme::colors().terminalFontSize;
        } else if (AppConfig::instance().font.terminalFontSize > 0) {
            fontSize = AppConfig::instance().font.terminalFontSize;
        } else {
            fontSize = 11;
        }
    }

    m_font.setFamily(fontFam);
    m_font.setPointSize(fontSize);
    m_font.setStyleHint(QFont::Monospace);

    m_cursorBlinkEnabled = config.cursorBlink;
    m_cursorShape = config.cursorShape;

    m_parser.setColorScheme(config.colorScheme);
    m_parser.setMaxScrollback(config.scrollbackLines);

    updateFontMetrics();
    recalculateGrid();
    update();
}

void TerminalWidget::setTerminalFont(const QString& family, int size) {
    if (!family.trimmed().isEmpty()) {
        m_font.setFamily(family.trimmed());
    }
    if (size > 0) {
        m_font.setPointSize(size);
    }
    m_font.setStyleHint(QFont::Monospace);
    updateFontMetrics();
    recalculateGrid();
    update();
}

void TerminalWidget::zoomIn() {
    int curSize = m_font.pointSize();
    if (curSize < 48) {
        setTerminalFont(QString(), curSize + 1);
    }
}

void TerminalWidget::zoomOut() {
    int curSize = m_font.pointSize();
    if (curSize > 6) {
        setTerminalFont(QString(), curSize - 1);
    }
}

void TerminalWidget::resetZoom() {
    int baseSize = m_config.fontSize > 0 ? m_config.fontSize : AppConfig::instance().font.terminalFontSize;
    if (baseSize <= 0) baseSize = 11;
    QString baseFamily = (!m_config.fontFamily.isEmpty() && m_config.fontFamily.compare("monospace", Qt::CaseInsensitive) != 0)
        ? m_config.fontFamily
        : AppConfig::instance().font.terminalFontFamily;
    if (baseFamily.isEmpty()) baseFamily = "Monospace";
    setTerminalFont(baseFamily, baseSize);
}

void TerminalWidget::applyThemeFont() {
    m_font = Theme::defaultTerminalFont();
    m_font.setStyleHint(QFont::Monospace);
    updateFontMetrics();
    recalculateGrid();
    update();
}

void TerminalWidget::applyTheme() {
    applyThemeFont();
    m_cursorShape = Theme::terminalCursorShape();
    m_cursorBlinkEnabled = Theme::terminalCursorBlink();
    m_parser.setColorScheme(m_config.colorScheme.isEmpty() ? "NiceTerm Dark" : m_config.colorScheme);
    update();
}

void TerminalWidget::updateFontMetrics() {
    m_fontNormal = m_font;
    m_fontNormal.setBold(false);
    m_fontNormal.setItalic(false);

    m_fontBold = m_font;
    m_fontBold.setBold(true);
    m_fontBold.setItalic(false);

    m_fontItalic = m_font;
    m_fontItalic.setBold(false);
    m_fontItalic.setItalic(true);

    m_fontBoldItalic = m_font;
    m_fontBoldItalic.setBold(true);
    m_fontBoldItalic.setItalic(true);

    QFontMetricsF fm(m_fontNormal);
    m_cellWidth = fm.horizontalAdvance('M');
    double lineSpacing = Theme::colors().terminalLineSpacing >= 0.5 ? Theme::colors().terminalLineSpacing : 1.0;
    m_cellHeight = std::ceil(fm.height() * lineSpacing);
    m_ascent = fm.ascent();
    if (m_cellWidth < 1.0) m_cellWidth = 8.0;
    if (m_cellHeight < 1.0) m_cellHeight = 16.0;
}

void TerminalWidget::appendData(const QByteArray& data) {
    m_parser.feed(data);
}

void TerminalWidget::clearScreen() {
    m_parser.clear();
}

void TerminalWidget::onBlinkTimeout() {
    if (m_cursorBlinkEnabled && hasFocus()) {
        m_cursorBlinkState = !m_cursorBlinkState;
        update();
    }
}

void TerminalWidget::onScrollValueChanged(int value) {
    int max = m_scrollBar->maximum();
    m_scrollOffset = max - value;
    update();
}

void TerminalWidget::updateScrollBar() {
    int scrollback = m_parser.scrollbackCount();
    m_scrollBar->setRange(0, scrollback);
    m_scrollBar->setPageStep(m_parser.rows());
    if (m_scrollOffset == 0) {
        m_scrollBar->setValue(scrollback);
    }
}

void TerminalWidget::recalculateGrid() {
    int sbWidth = m_scrollBar->sizeHint().width();
    int availWidth = std::max(10, width() - sbWidth);
    int availHeight = std::max(10, height());

    int newCols = std::max(10, static_cast<int>(availWidth / m_cellWidth));
    int newRows = std::max(4, static_cast<int>(availHeight / m_cellHeight));

    if (newCols != m_parser.cols() || newRows != m_parser.rows()) {
        m_parser.resize(newRows, newCols);
        emit terminalResized(newRows, newCols);
    }
}

void TerminalWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    int sbWidth = m_scrollBar->sizeHint().width();
    m_scrollBar->setGeometry(width() - sbWidth, 0, sbWidth, height());
    recalculateGrid();
    updateScrollBar();
}

void TerminalWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);

    QRgb defaultBg = m_parser.defaultBgColor();
    painter.fillRect(rect(), QColor(defaultBg));

    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    int cols = m_parser.cols();

    int startLineIndex = scrollback - m_scrollOffset;

    for (int r = 0; r < rows; ++r) {
        int currentLineIdx = startLineIndex + r;
        const TerminalLine& line = (currentLineIdx < scrollback)
            ? m_parser.getScrollbackLine(currentLineIdx)
            : m_parser.getScreenLine(currentLineIdx - scrollback);

        int lineSize = line.size();
        // Fast skip of trailing blanks: find effective column width of text/colored cells
        int effectiveCols = std::min(cols, lineSize);
        while (effectiveCols > 0) {
            const TerminalCell& c = line[effectiveCols - 1];
            if (c.bgColor != defaultBg || c.attributes != 0 || (c.codepoint != 0 && c.codepoint != ' ')) {
                break;
            }
            effectiveCols--;
        }

        if (effectiveCols == 0) {
            continue; // Entire row is blank on default background (already filled by fillRect)
        }

        qreal y = r * m_cellHeight;

        // Group runs of cells with identical style for fast batch rendering
        int col = 0;
        while (col < effectiveCols) {
            const TerminalCell& cell = line[col];

            // Skip continuation cell of a 2-column wide character
            if (cell.hasAttribute(Attr_WideContinuation)) {
                col++;
                continue;
            }

            int runStart = col;
            QString runText;
            runText.reserve(effectiveCols - col);
            int runCellCount = 0;

            // Wide character (width 2)
            if (cell.width == 2) {
                char32_t cp = cell.codepoint == 0 ? ' ' : cell.codepoint;
                if (cp < 0x10000) {
                    runText.append(QChar(static_cast<ushort>(cp)));
                } else {
                    cp -= 0x10000;
                    runText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                    runText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
                }
                runCellCount = 2;
                col += 2; // Wide char advances 2 columns
            } else {
                // Batch adjacent normal width cells with identical style
                while (col < effectiveCols) {
                    const TerminalCell& nextCell = line[col];
                    if (nextCell.width == 2 || nextCell.hasAttribute(Attr_WideContinuation)) {
                        break;
                    }
                    if (nextCell.bgColor != cell.bgColor ||
                        nextCell.fgColor != cell.fgColor ||
                        nextCell.attributes != cell.attributes) {
                        break;
                    }
                    char32_t cp = nextCell.codepoint == 0 ? ' ' : nextCell.codepoint;
                    if (cp < 0x10000) {
                        runText.append(QChar(static_cast<ushort>(cp)));
                    } else {
                        cp -= 0x10000;
                        runText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                        runText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
                    }
                    col++;
                    runCellCount++;
                }
            }

            qreal x = runStart * m_cellWidth;
            qreal runWidth = runCellCount * m_cellWidth;

            // Background
            QRgb bg = cell.bgColor;
            QRgb fg = cell.fgColor;
            if (cell.hasAttribute(Attr_Reverse)) {
                std::swap(bg, fg);
            }

            if (bg != defaultBg) {
                painter.fillRect(QRectF(x, y, runWidth, m_cellHeight), QColor(bg));
            }

            // Skip font drawing for runs of spaces on default background without underline
            bool isAllSpaces = true;
            for (int k = 0; k < runText.size(); ++k) {
                if (runText[k] != ' ') {
                    isAllSpaces = false;
                    break;
                }
            }
            if (isAllSpaces && bg == defaultBg && !cell.hasAttribute(Attr_Underline)) {
                continue;
            }

            // Foreground font styling with cached fonts
            bool isBold = cell.hasAttribute(Attr_Bold);
            bool isItalic = cell.hasAttribute(Attr_Italic);
            if (isBold && isItalic) {
                painter.setFont(m_fontBoldItalic);
            } else if (isBold) {
                painter.setFont(m_fontBold);
            } else if (isItalic) {
                painter.setFont(m_fontItalic);
            } else {
                painter.setFont(m_fontNormal);
            }

            QColor textColor(fg);
            if (cell.hasAttribute(Attr_Dim)) {
                textColor.setAlpha(150);
            }
            painter.setPen(textColor);

            painter.drawText(QPointF(x, y + m_ascent), runText);

            if (cell.hasAttribute(Attr_Underline)) {
                painter.drawLine(QPointF(x, y + m_cellHeight - 1), QPointF(x + runWidth, y + m_cellHeight - 1));
            }
        }
    }

    // Draw text selection overlay
    if (m_hasSelection) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(Theme::terminalSelectionColor());

        if (m_selectionMode == SelectionMode::Rectangular) {
            int minLine = std::min(m_selectionStart.line, m_selectionEnd.line);
            int maxLine = std::max(m_selectionStart.line, m_selectionEnd.line);
            int minCol = std::min(m_selectionStart.col, m_selectionEnd.col);
            int maxCol = std::max(m_selectionStart.col, m_selectionEnd.col);

            for (int r = 0; r < rows; ++r) {
                int lineIdx = startLineIndex + r;
                if (lineIdx >= minLine && lineIdx <= maxLine) {
                    qreal sx = minCol * m_cellWidth;
                    qreal sy = r * m_cellHeight;
                    qreal sw = (maxCol - minCol + 1) * m_cellWidth;
                    painter.drawRect(QRectF(sx, sy, sw, m_cellHeight));
                }
            }
        } else {
            BufferCoord start = m_selectionStart;
            BufferCoord end = m_selectionEnd;
            if (end < start) {
                std::swap(start, end);
            }

            for (int r = 0; r < rows; ++r) {
                int lineIdx = startLineIndex + r;
                if (lineIdx < start.line || lineIdx > end.line) continue;

                int selColStart = (lineIdx == start.line) ? start.col : 0;
                int selColEnd = (lineIdx == end.line) ? end.col : cols - 1;
                if (selColStart <= selColEnd) {
                    qreal sx = selColStart * m_cellWidth;
                    qreal sy = r * m_cellHeight;
                    qreal sw = (selColEnd - selColStart + 1) * m_cellWidth;
                    painter.drawRect(QRectF(sx, sy, sw, m_cellHeight));
                }
            }
        }
    }

    // Draw cursor if live view and cursor visible
    if (m_scrollOffset == 0 && m_parser.isCursorVisible()) {
        int cRow = m_parser.cursorRow();
        int cCol = m_parser.cursorCol();
        if (cRow >= 0 && cRow < rows && cCol >= 0 && cCol < cols) {
            const TerminalLine& activeLine = m_parser.getScreenLine(cRow);
            int curWidth = (cCol < activeLine.size() && activeLine[cCol].width == 2) ? 2 : 1;
            qreal cx = cCol * m_cellWidth;
            qreal cy = cRow * m_cellHeight;
            qreal curPixelWidth = curWidth * m_cellWidth;

            if (!m_cursorBlinkEnabled || m_cursorBlinkState || !hasFocus()) {
                QColor cursorColor = Theme::terminalCursorColor();
                if (!hasFocus()) {
                    // Hollow rect when unfocused
                    painter.setPen(cursorColor);
                    painter.setBrush(Qt::NoBrush);
                    painter.drawRect(QRectF(cx, cy, curPixelWidth, m_cellHeight));
                } else if (m_cursorShape == "Underline") {
                    painter.fillRect(QRectF(cx, cy + m_cellHeight - 2, curPixelWidth, 2), cursorColor);
                } else if (m_cursorShape == "Bar") {
                    painter.fillRect(QRectF(cx, cy, 2, m_cellHeight), cursorColor);
                } else { // Block
                    painter.fillRect(QRectF(cx, cy, curPixelWidth, m_cellHeight), cursorColor);
                    // Draw inverted character underneath block
                    if (cCol < activeLine.size() && activeLine[cCol].codepoint > 32) {
                        char32_t cp = activeLine[cCol].codepoint;
                        painter.setPen(QColor(defaultBg));
                        QString curChar;
                        if (cp < 0x10000) {
                            curChar.append(QChar(static_cast<ushort>(cp)));
                        } else {
                            cp -= 0x10000;
                            curChar.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                            curChar.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
                        }
                        painter.drawText(QPointF(cx, cy + m_ascent), curChar);
                    }
                }
            }
        }
    }
}

QSize TerminalWidget::sizeHint() const {
    return QSize(static_cast<int>(m_cellWidth * m_parser.cols()),
                 static_cast<int>(m_cellHeight * m_parser.rows()));
}

QSize TerminalWidget::minimumSizeHint() const {
    return QSize(static_cast<int>(m_cellWidth * 10),
                 static_cast<int>(m_cellHeight * 4));
}

bool TerminalWidget::shouldSendToTerminal(QKeyEvent* event) const {
    if (!event) return false;
    Qt::KeyboardModifiers mods = event->modifiers();

    // 1. In-terminal copy & paste shortcuts (Ctrl+Shift+C, Ctrl+Shift+V, Ctrl+Shift+A)
    if ((mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_C || event->key() == Qt::Key_V || event->key() == Qt::Key_A) {
            return true;
        }
        // Dedicated application actions (Ctrl+Shift+T, Ctrl+Shift+W, Ctrl+Shift+D, Ctrl+Shift+E, Ctrl+Shift+O, etc.)
        // bubble up to MainWindow actions.
        return false;
    }

    // Ctrl+Insert (Copy) and Shift+Insert (Paste)
    if ((mods == Qt::ControlModifier || mods == Qt::ShiftModifier) && event->key() == Qt::Key_Insert) {
        return true;
    }

    // 2. Alt+L is reserved for Application Logging toggle
    if (mods == Qt::AltModifier && event->key() == Qt::Key_L) {
        return false;
    }

    // 3. Pure Ctrl combinations: All control sequences (Ctrl+A .. Ctrl+Z, Ctrl+Space, etc.)
    // must be delivered directly to the terminal PTY to preserve shell semantics.
    if ((mods & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier)) == Qt::ControlModifier) {
        int key = event->key();
        if ((key >= Qt::Key_A && key <= Qt::Key_Z) ||
            key == Qt::Key_Space || key == Qt::Key_At ||
            key == Qt::Key_BracketLeft || key == Qt::Key_Backslash ||
            key == Qt::Key_BracketRight || key == Qt::Key_AsciiCircum ||
            key == Qt::Key_Underscore) {
            return true;
        }
    }

    // 4. Standard terminal control and navigation keys
    switch (event->key()) {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Backspace:
    case Qt::Key_Escape:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Insert:
    case Qt::Key_Delete:
        return true;
    default:
        break;
    }

    // Function keys F1 - F12
    if (event->key() >= Qt::Key_F1 && event->key() <= Qt::Key_F12) {
        return true;
    }

    return false;
}

bool TerminalWidget::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (shouldSendToTerminal(keyEvent)) {
            event->accept();
            return true;
        }
    } else if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Tab || keyEvent->key() == Qt::Key_Backtab) {
            keyPressEvent(keyEvent);
            return true;
        }
    }
    return QWidget::event(event);
}

bool TerminalWidget::focusNextPrevChild(bool next) {
    Q_UNUSED(next);
    // Prevent Qt focus navigation on Tab/Backtab so terminal receives tab auto-completion
    return false;
}

void TerminalWidget::keyPressEvent(QKeyEvent* event) {
    // Jump to live screen on typing
    if (m_scrollOffset > 0) {
        m_scrollOffset = 0;
        updateScrollBar();
        update();
    }

    // Clear selection on Escape
    if (m_hasSelection && event->key() == Qt::Key_Escape) {
        clearSelection();
        return;
    }

    // Check Ctrl + Shift shortcuts
    if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_C) {
            copySelectionToClipboard();
            return;
        } else if (event->key() == Qt::Key_V) {
            pasteFromClipboard();
            return;
        } else if (event->key() == Qt::Key_A) {
            selectAll();
            return;
        }
    }

    // Ctrl+Insert (Copy) and Shift+Insert (Paste)
    if (event->modifiers() == Qt::ControlModifier && event->key() == Qt::Key_Insert) {
        copySelectionToClipboard();
        return;
    }
    if (event->modifiers() == Qt::ShiftModifier && event->key() == Qt::Key_Insert) {
        pasteFromClipboard();
        return;
    }

    // Calculate standard xterm modifier parameter:
    // 1: none, 2: Shift, 3: Alt, 4: Shift+Alt, 5: Ctrl, 6: Shift+Ctrl, 7: Alt+Ctrl, 8: Shift+Alt+Ctrl
    int mod = 1;
    if (event->modifiers() & Qt::ShiftModifier) mod += 1;
    if (event->modifiers() & Qt::AltModifier) mod += 2;
    if (event->modifiers() & Qt::ControlModifier) mod += 4;

    bool appCursor = m_parser.isCursorKeysApplicationMode();

    QByteArray data;

    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (event->modifiers() & Qt::AltModifier) {
            data.append("\x1B\r");
        } else {
            data.append("\r");
        }
        break;

    case Qt::Key_Backspace:
        if (event->modifiers() & Qt::AltModifier) {
            data.append("\x1B\x7F"); // Alt+Backspace (word rubout in bash)
        } else if (event->modifiers() & Qt::ControlModifier) {
            data.append("\x08"); // Ctrl+Backspace (BS)
        } else {
            data.append("\x7F"); // Standard backspace (DEL)
        }
        break;

    case Qt::Key_Tab:
        if (event->modifiers() & Qt::ShiftModifier) {
            data.append("\x1B[Z"); // Shift+Tab (BackTab)
        } else if (event->modifiers() & Qt::AltModifier) {
            data.append("\x1B\t");
        } else {
            data.append("\t");
        }
        break;

    case Qt::Key_Backtab:
        data.append("\x1B[Z");
        break;

    case Qt::Key_Escape:
        data.append("\x1B");
        break;

    case Qt::Key_Up:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOA" : "\x1B[A");
        } else {
            data.append(QString("\x1B[1;%1A").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Down:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOB" : "\x1B[B");
        } else {
            data.append(QString("\x1B[1;%1B").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Right:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOC" : "\x1B[C");
        } else {
            data.append(QString("\x1B[1;%1C").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Left:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOD" : "\x1B[D");
        } else {
            data.append(QString("\x1B[1;%1D").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Home:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOH" : "\x1B[H");
        } else {
            data.append(QString("\x1B[1;%1H").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_End:
        if (mod == 1) {
            data.append(appCursor ? "\x1BOF" : "\x1B[F");
        } else {
            data.append(QString("\x1B[1;%1F").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_PageUp:
        if (mod == 1) {
            data.append("\x1B[5~");
        } else {
            data.append(QString("\x1B[5;%1~").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_PageDown:
        if (mod == 1) {
            data.append("\x1B[6~");
        } else {
            data.append(QString("\x1B[6;%1~").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Insert:
        if (mod == 1) {
            data.append("\x1B[2~");
        } else {
            data.append(QString("\x1B[2;%1~").arg(mod).toUtf8());
        }
        break;

    case Qt::Key_Delete:
        if (mod == 1) {
            data.append("\x1B[3~");
        } else {
            data.append(QString("\x1B[3;%1~").arg(mod).toUtf8());
        }
        break;

    // Function keys F1 - F4
    case Qt::Key_F1:
        data.append(mod == 1 ? "\x1BOP" : QString("\x1B[1;%1P").arg(mod).toUtf8());
        break;
    case Qt::Key_F2:
        data.append(mod == 1 ? "\x1BOQ" : QString("\x1B[1;%1Q").arg(mod).toUtf8());
        break;
    case Qt::Key_F3:
        data.append(mod == 1 ? "\x1BOR" : QString("\x1B[1;%1R").arg(mod).toUtf8());
        break;
    case Qt::Key_F4:
        data.append(mod == 1 ? "\x1BOS" : QString("\x1B[1;%1S").arg(mod).toUtf8());
        break;

    // Function keys F5 - F12
    case Qt::Key_F5:
        data.append(mod == 1 ? "\x1B[15~" : QString("\x1B[15;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F6:
        data.append(mod == 1 ? "\x1B[17~" : QString("\x1B[17;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F7:
        data.append(mod == 1 ? "\x1B[18~" : QString("\x1B[18;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F8:
        data.append(mod == 1 ? "\x1B[19~" : QString("\x1B[19;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F9:
        data.append(mod == 1 ? "\x1B[20~" : QString("\x1B[20;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F10:
        data.append(mod == 1 ? "\x1B[21~" : QString("\x1B[21;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F11:
        data.append(mod == 1 ? "\x1B[23~" : QString("\x1B[23;%1~").arg(mod).toUtf8());
        break;
    case Qt::Key_F12:
        data.append(mod == 1 ? "\x1B[24~" : QString("\x1B[24;%1~").arg(mod).toUtf8());
        break;

    default: {
        // Control key combinations
        if (event->modifiers() & Qt::ControlModifier) {
            int key = event->key();
            if (key >= Qt::Key_A && key <= Qt::Key_Z) {
                char c = static_cast<char>(key - Qt::Key_A + 1);
                if (event->modifiers() & Qt::AltModifier) data.append("\x1B");
                data.append(c);
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_Space || key == Qt::Key_At) {
                if (event->modifiers() & Qt::AltModifier) data.append("\x1B");
                data.append('\0'); // Ctrl+Space or Ctrl+@ (NUL)
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_BracketLeft) {
                data.append("\x1B"); // Ctrl+[ (ESC)
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_Backslash) {
                data.append("\x1C"); // Ctrl+\ (SIGQUIT)
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_BracketRight) {
                data.append("\x1D"); // Ctrl+]
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_AsciiCircum || key == Qt::Key_6) {
                data.append("\x1E"); // Ctrl+^
                emit sendData(data);
                return;
            }
            if (key == Qt::Key_Underscore || key == Qt::Key_Slash || key == Qt::Key_Minus) {
                data.append("\x1F"); // Ctrl+_
                emit sendData(data);
                return;
            }
        }

        // Alt+Key (Meta prefix)
        if (event->modifiers() & Qt::AltModifier) {
            QString text = event->text();
            if (!text.isEmpty()) {
                data.append("\x1B" + text.toUtf8());
                emit sendData(data);
                return;
            }
        }

        // Standard text
        QString text = event->text();
        if (!text.isEmpty()) {
            data.append(text.toUtf8());
        }
        break;
    }
    }

    if (!data.isEmpty()) {
        emit sendData(data);
    }
}

int TerminalWidget::mouseButtonCode(Qt::MouseButton btn) const {
    switch (btn) {
    case Qt::LeftButton: return 0;
    case Qt::MiddleButton: return 1;
    case Qt::RightButton: return 2;
    default: return 0;
    }
}

QByteArray TerminalWidget::encodeMouseEvent(int button, bool isRelease, bool isMotion, const QPoint& cell, Qt::KeyboardModifiers modifiers) {
    int cx = std::clamp(cell.x() + 1, 1, m_parser.cols());
    int cy = std::clamp(cell.y() + 1, 1, m_parser.rows());

    int mod = 0;
    if (modifiers & Qt::ShiftModifier)   mod |= 4;
    if (modifiers & Qt::AltModifier)     mod |= 8;
    if (modifiers & Qt::ControlModifier) mod |= 16;

    int cb = button | mod;
    if (isMotion) {
        cb |= 32;
    }

    MouseFormat format = m_parser.mouseFormat();

    // SGR Extended Mode (Mode 1006)
    if (format == MouseFormat::Sgr) {
        char finalChar = isRelease ? 'm' : 'M';
        return QString("\x1B[<%1;%2;%3%4").arg(cb).arg(cx).arg(cy).arg(finalChar).toUtf8();
    }

    // Urxvt Extended Mode (Mode 1015)
    if (format == MouseFormat::Urxvt) {
        int uCb = isRelease ? (3 | mod | (isMotion ? 32 : 0)) : cb;
        return QString("\x1B[%1;%2;%3M").arg(uCb + 32).arg(cx).arg(cy).toUtf8();
    }

    // Legacy X10 / Normal Mode (Mode 9 / 1000 / 1002 / 1003)
    int legacyCb = isRelease ? (3 | mod | (isMotion ? 32 : 0)) : cb;
    int clampedX = std::clamp(cx, 1, 223);
    int clampedY = std::clamp(cy, 1, 223);

    QByteArray data;
    data.append("\x1B[M");
    data.append(static_cast<char>(legacyCb + 32));
    data.append(static_cast<char>(clampedX + 32));
    data.append(static_cast<char>(clampedY + 32));
    return data;
}

static int consumeAccumulatedSteps(int& remainder, int delta, int threshold) {
    if (delta == 0 || threshold <= 0) return 0;
    if ((remainder > 0 && delta < 0) || (remainder < 0 && delta > 0)) {
        remainder = 0;
    }
    remainder += delta;
    int steps = remainder / threshold;
    remainder %= threshold;
    return steps;
}

void TerminalWidget::wheelEvent(QWheelEvent* event) {
    int deltaY = event->angleDelta().y();
    if (deltaY == 0 && event->pixelDelta().y() != 0 && m_cellHeight > 0) {
        // Convert pixelDelta to angleDelta-equivalent (40 angle units = 1 line)
        deltaY = static_cast<int>((event->pixelDelta().y() / m_cellHeight) * 40.0);
    }

    // Ctrl + Mouse Wheel for font zoom
    if (event->modifiers() & Qt::ControlModifier) {
        int steps = consumeAccumulatedSteps(m_zoomRemainder, deltaY, 120);
        if (steps > 0) {
            for (int i = 0; i < steps; ++i) zoomIn();
        } else if (steps < 0) {
            for (int i = 0; i < -steps; ++i) zoomOut();
        }
        event->accept();
        return;
    }

    // Universal Shift-bypass: Shift+Wheel always scrolls local scrollback buffer
    if (event->modifiers() & Qt::ShiftModifier) {
        int lines = consumeAccumulatedSteps(m_scrollRemainder, deltaY, 40);
        if (lines != 0) {
            int scrollback = m_parser.scrollbackCount();
            m_scrollOffset = std::clamp(m_scrollOffset + lines, 0, scrollback);
            if (m_scrollBar->maximum() != scrollback) {
                m_scrollBar->setRange(0, scrollback);
            }
            m_scrollBar->setValue(scrollback - m_scrollOffset);
            update();
        }
        event->accept();
        return;
    }

    MouseTrackingMode tracking = m_parser.mouseTracking();

    if (tracking != MouseTrackingMode::None) {
        // Report mouse wheel events to the application (htop, vim, tmux, mc)
        int delta = deltaY != 0 ? deltaY : event->angleDelta().x();
        if (delta == 0) {
            event->accept();
            return;
        }

        int clicks = consumeAccumulatedSteps(m_mouseWheelRemainder, delta, 120);
        if (clicks != 0) {
            bool wheelUp = clicks > 0;
            int button = wheelUp ? 64 : 65;
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            QPoint cell = pixelToCell(event->position().toPoint());
#else
            QPoint cell = pixelToCell(event->pos());
#endif
            int count = qAbs(clicks);
            for (int i = 0; i < count; ++i) {
                QByteArray seq = encodeMouseEvent(button, false, false, cell, event->modifiers());
                emit sendData(seq);
            }
        }
        event->accept();
        return;
    }

    // If mouse tracking is disabled, check if Alternate Scroll (mode 1007) in Alt Screen is active
    if (m_parser.isUsingAltScreen() && m_parser.isAlternateScroll()) {
        int lines = consumeAccumulatedSteps(m_scrollRemainder, deltaY, 40);
        if (lines != 0) {
            bool wheelUp = lines > 0;
            bool appCursor = m_parser.isCursorKeysApplicationMode();
            QByteArray arrowSeq = wheelUp ? (appCursor ? "\x1BOA" : "\x1B[A")
                                          : (appCursor ? "\x1BOB" : "\x1B[B");
            QByteArray fullSeq;
            int count = qAbs(lines);
            for (int i = 0; i < count; ++i) {
                fullSeq.append(arrowSeq);
            }
            emit sendData(fullSeq);
        }
        event->accept();
        return;
    }

    // Default: scroll local scrollback buffer (accumulates fractional touchpad deltas; 40 units = 1 line, 120 = 3 lines)
    int lines = consumeAccumulatedSteps(m_scrollRemainder, deltaY, 40);
    if (lines != 0) {
        int scrollback = m_parser.scrollbackCount();
        m_scrollOffset = std::clamp(m_scrollOffset + lines, 0, scrollback);
        if (m_scrollBar->maximum() != scrollback) {
            m_scrollBar->setRange(0, scrollback);
        }
        m_scrollBar->setValue(scrollback - m_scrollOffset);
        update();
    }
    event->accept();
}

QPoint TerminalWidget::pixelToCell(const QPoint& pt) const {
    int col = static_cast<int>(pt.x() / m_cellWidth);
    int row = static_cast<int>(pt.y() / m_cellHeight);
    return QPoint(std::clamp(col, 0, m_parser.cols() - 1),
                  std::clamp(row, 0, m_parser.rows() - 1));
}

BufferCoord TerminalWidget::pixelToBufferCoord(const QPoint& pt) const {
    int col = std::clamp(static_cast<int>(pt.x() / m_cellWidth), 0, m_parser.cols() - 1);
    int row = std::clamp(static_cast<int>(pt.y() / m_cellHeight), 0, m_parser.rows() - 1);
    int startLineIndex = m_parser.scrollbackCount() - m_scrollOffset;
    int line = std::clamp(startLineIndex + row, 0, m_parser.scrollbackCount() + m_parser.rows() - 1);
    return BufferCoord{col, line};
}

const TerminalLine* TerminalWidget::getLineAt(int absoluteLine) const {
    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    if (absoluteLine < 0 || absoluteLine >= scrollback + rows) {
        return nullptr;
    }
    if (absoluteLine < scrollback) {
        return &m_parser.getScrollbackLine(absoluteLine);
    }
    return &m_parser.getScreenLine(absoluteLine - scrollback);
}

void TerminalWidget::findWordBoundaries(const BufferCoord& pos, BufferCoord& start, BufferCoord& end) const {
    start = pos;
    end = pos;
    const TerminalLine* linePtr = getLineAt(pos.line);
    if (!linePtr || linePtr->isEmpty()) return;
    const TerminalLine& line = *linePtr;
    int cols = m_parser.cols();
    if (pos.col < 0 || pos.col >= line.size()) return;

    auto isWordChar = [](char32_t cp) -> bool {
        if (cp == 0 || cp == ' ') return false;
        if (cp < 128) {
            char c = static_cast<char>(cp);
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                   c == '_' || c == '-' || c == '.' || c == '/' || c == '\\' ||
                   c == '@' || c == ':' || c == '~' || c == '%' || c == '+' ||
                   c == '$' || c == '=' || c == '#' || c == '?' || c == '&';
        }
        return QChar::isLetterOrNumber(static_cast<uint>(cp));
    };

    char32_t clickedCp = line[pos.col].codepoint;
    bool clickedIsWord = isWordChar(clickedCp);
    bool clickedIsSpace = (clickedCp == 0 || clickedCp == ' ');

    int left = pos.col;
    while (left > 0) {
        char32_t cp = line[left - 1].codepoint;
        if (clickedIsWord && isWordChar(cp)) {
            left--;
        } else if (clickedIsSpace && (cp == 0 || cp == ' ')) {
            left--;
        } else if (!clickedIsWord && !clickedIsSpace && cp == clickedCp) {
            left--;
        } else {
            break;
        }
    }

    int right = pos.col;
    while (right < cols - 1 && right + 1 < line.size()) {
        char32_t cp = line[right + 1].codepoint;
        if (clickedIsWord && isWordChar(cp)) {
            right++;
        } else if (clickedIsSpace && (cp == 0 || cp == ' ')) {
            right++;
        } else if (!clickedIsWord && !clickedIsSpace && cp == clickedCp) {
            right++;
        } else {
            break;
        }
    }

    start.col = left;
    end.col = right;
}

void TerminalWidget::findLineBoundaries(int line, BufferCoord& start, BufferCoord& end) const {
    start = BufferCoord{0, line};
    int cols = m_parser.cols();
    end = BufferCoord{cols - 1, line};

    const TerminalLine* linePtr = getLineAt(line);
    if (linePtr && !linePtr->isEmpty()) {
        const TerminalLine& l = *linePtr;
        int lastNonSpace = -1;
        for (int c = std::min(cols, (int)l.size()) - 1; c >= 0; --c) {
            if (l[c].codepoint != 0 && l[c].codepoint != ' ') {
                lastNonSpace = c;
                break;
            }
        }
        if (lastNonSpace >= 0) {
            end.col = lastNonSpace;
        }
    }
}

void TerminalWidget::mousePressEvent(QMouseEvent* event) {
    MouseTrackingMode tracking = m_parser.mouseTracking();
    bool shiftHeld = (event->modifiers() & Qt::ShiftModifier);

    // Universal Shift-bypass: Shift+Click bypasses mouse reporting for local text selection
    if (shiftHeld || tracking == MouseTrackingMode::None) {
        if (event->button() == Qt::LeftButton) {
            qint64 now = QDateTime::currentMSecsSinceEpoch();
            int doubleClickInterval = QApplication::doubleClickInterval();
            int clickDist = (event->pos() - m_lastClickPos).manhattanLength();

            if (now - m_lastClickTime <= doubleClickInterval && clickDist <= QApplication::startDragDistance()) {
                m_clickCount++;
            } else {
                m_clickCount = 1;
            }
            m_lastClickTime = now;
            m_lastClickPos = event->pos();

            BufferCoord coord = pixelToBufferCoord(event->pos());
            bool altHeld = (event->modifiers() & Qt::AltModifier);

            if (m_clickCount == 2) {
                // Double click: Word selection
                m_selectionMode = SelectionMode::Word;
                findWordBoundaries(coord, m_selectionStart, m_selectionEnd);
                m_dragAnchorStart = m_selectionStart;
                m_dragAnchorEnd = m_selectionEnd;
                m_hasSelection = true;
                m_isSelecting = true;
                update();
                QWidget::mousePressEvent(event);
                return;
            } else if (m_clickCount >= 3) {
                // Triple click: Line selection
                m_selectionMode = SelectionMode::Line;
                findLineBoundaries(coord.line, m_selectionStart, m_selectionEnd);
                m_dragAnchorStart = m_selectionStart;
                m_dragAnchorEnd = m_selectionEnd;
                m_hasSelection = true;
                m_isSelecting = true;
                update();
                QWidget::mousePressEvent(event);
                return;
            }

            // Single click: Character or Rectangular selection
            m_selectionMode = altHeld ? SelectionMode::Rectangular : SelectionMode::Character;
            m_isSelecting = true;
            m_hasSelection = false;
            m_selectionStart = coord;
            m_selectionEnd = coord;
            m_dragAnchorStart = coord;
            m_dragAnchorEnd = coord;
            update();
        }
        QWidget::mousePressEvent(event);
        return;
    }

    // Application mouse tracking
    m_pressedMouseButton = event->button();
    QPoint cell = pixelToCell(event->pos());
    m_lastReportedCell = cell;

    int buttonCode = mouseButtonCode(event->button());
    QByteArray seq = encodeMouseEvent(buttonCode, false, false, cell, event->modifiers());
    emit sendData(seq);

    QWidget::mousePressEvent(event);
}

void TerminalWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    MouseTrackingMode tracking = m_parser.mouseTracking();
    bool shiftHeld = (event->modifiers() & Qt::ShiftModifier);

    if (shiftHeld || tracking == MouseTrackingMode::None) {
        if (event->button() == Qt::LeftButton) {
            BufferCoord coord = pixelToBufferCoord(event->pos());
            m_selectionMode = SelectionMode::Word;
            findWordBoundaries(coord, m_selectionStart, m_selectionEnd);
            m_dragAnchorStart = m_selectionStart;
            m_dragAnchorEnd = m_selectionEnd;
            m_hasSelection = true;
            m_isSelecting = true;
            if (m_autoCopy) {
                copySelectionToClipboard(false);
            }
            update();
            event->accept();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_isSelecting) {
        BufferCoord currentCoord = pixelToBufferCoord(event->pos());

        if (m_selectionMode == SelectionMode::Character || m_selectionMode == SelectionMode::Rectangular) {
            m_selectionEnd = currentCoord;
            m_hasSelection = (m_selectionStart != m_selectionEnd);
        } else if (m_selectionMode == SelectionMode::Word) {
            BufferCoord wStart, wEnd;
            findWordBoundaries(currentCoord, wStart, wEnd);
            if (currentCoord < m_dragAnchorStart) {
                m_selectionStart = wStart;
                m_selectionEnd = m_dragAnchorEnd;
            } else {
                m_selectionStart = m_dragAnchorStart;
                m_selectionEnd = wEnd;
            }
            m_hasSelection = true;
        } else if (m_selectionMode == SelectionMode::Line) {
            int cols = m_parser.cols();
            if (currentCoord.line < m_dragAnchorStart.line) {
                m_selectionStart = BufferCoord{0, currentCoord.line};
                m_selectionEnd = BufferCoord{cols - 1, m_dragAnchorEnd.line};
            } else {
                m_selectionStart = BufferCoord{0, m_dragAnchorStart.line};
                m_selectionEnd = BufferCoord{cols - 1, currentCoord.line};
            }
            m_hasSelection = true;
        }

        update();
        QWidget::mouseMoveEvent(event);
        return;
    }

    MouseTrackingMode tracking = m_parser.mouseTracking();
    bool shiftHeld = (event->modifiers() & Qt::ShiftModifier);

    if (shiftHeld || tracking == MouseTrackingMode::None || tracking == MouseTrackingMode::X10) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Mode 1000 (Normal): does not report motion
    if (tracking == MouseTrackingMode::Normal) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Mode 1002 (ButtonEvent): only reports motion if a button is currently pressed
    if (tracking == MouseTrackingMode::ButtonEvent && event->buttons() == Qt::NoButton) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Mode 1003 (AnyEvent): reports motion always, with or without button pressed
    QPoint cell = pixelToCell(event->pos());
    if (cell == m_lastReportedCell) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    m_lastReportedCell = cell;

    int buttonCode = 3; // Default for no button pressed in motion
    if (event->buttons() & Qt::LeftButton) {
        buttonCode = 0;
    } else if (event->buttons() & Qt::MiddleButton) {
        buttonCode = 1;
    } else if (event->buttons() & Qt::RightButton) {
        buttonCode = 2;
    }

    QByteArray seq = encodeMouseEvent(buttonCode, false, true, cell, event->modifiers());
    emit sendData(seq);

    QWidget::mouseMoveEvent(event);
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isSelecting && event->button() == Qt::LeftButton) {
        m_isSelecting = false;
        if (m_hasSelection && m_autoCopy) {
            copySelectionToClipboard(false);
        }
        update();
        QWidget::mouseReleaseEvent(event);
        return;
    }

    MouseTrackingMode tracking = m_parser.mouseTracking();
    bool shiftHeld = (event->modifiers() & Qt::ShiftModifier);

    // Middle-click paste when not reporting to app
    if (event->button() == Qt::MiddleButton && (shiftHeld || tracking == MouseTrackingMode::None)) {
        QClipboard* cb = QApplication::clipboard();
        QString text;
        if (cb->supportsSelection()) {
            text = cb->text(QClipboard::Selection);
        }
        if (text.isEmpty()) {
            text = cb->text(QClipboard::Clipboard);
        }
        if (!text.isEmpty()) {
            if (m_parser.isBracketedPasteMode()) {
                emit sendData("\x1B[200~" + text.toUtf8() + "\x1B[201~");
            } else {
                emit sendData(text.toUtf8());
            }
        }
        event->accept();
        return;
    }

    // X10 mode does not report release. If tracking is None or Shift held, nothing to report.
    if (shiftHeld || tracking == MouseTrackingMode::None || tracking == MouseTrackingMode::X10) {
        m_pressedMouseButton = Qt::NoButton;
        QWidget::mouseReleaseEvent(event);
        return;
    }

    QPoint cell = pixelToCell(event->pos());
    m_lastReportedCell = cell;

    int buttonCode = mouseButtonCode(event->button());
    QByteArray seq = encodeMouseEvent(buttonCode, true, false, cell, event->modifiers());
    emit sendData(seq);

    m_pressedMouseButton = Qt::NoButton;
    QWidget::mouseReleaseEvent(event);
}

void TerminalWidget::contextMenuEvent(QContextMenuEvent* event) {
    MouseTrackingMode tracking = m_parser.mouseTracking();
    bool shiftHeld = (event->modifiers() & Qt::ShiftModifier);

    // If mouse tracking is active (e.g. htop/vim), allow Shift+RightClick to bypass
    if (!shiftHeld && tracking != MouseTrackingMode::None) {
        return;
    }

    QMenu menu(this);

    // Copy action
    auto copyAct = menu.addAction(IconHelper::createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="9" y="9" width="13" height="13" rx="2" ry="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/></svg>)"),
                                  "&Copy", this, [this]() { copySelectionToClipboard(false); },
                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    copyAct->setEnabled(m_hasSelection);

    // Copy Clean Text action
    auto copyCleanAct = menu.addAction("Copy &Clean Text", this, [this]() { copySelectionToClipboard(true); });
    copyCleanAct->setToolTip("Copies selection with trailing whitespace trimmed from each line");
    copyCleanAct->setEnabled(m_hasSelection);

    menu.addSeparator();

    // Paste action
    auto cb = QApplication::clipboard();
    auto pasteAct = menu.addAction(IconHelper::createIcon(R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M16 4h2a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h2"/><rect x="8" y="2" width="8" height="4" rx="1" ry="1"/></svg>)"),
                                   "&Paste", this, &TerminalWidget::pasteFromClipboard,
                                   QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    pasteAct->setEnabled(!cb->text().isEmpty());

    // Select All
    menu.addAction("Select &All", this, &TerminalWidget::selectAll, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));

    menu.addSeparator();

    // Buffer actions
    menu.addAction("Copy &Visible Screen", this, &TerminalWidget::copyVisibleScreenToClipboard);
    menu.addAction("Copy Full &Scrollback History", this, &TerminalWidget::copyScrollbackBufferToClipboard);

    menu.addSeparator();

    // Clear buffer actions
    menu.addAction("Clear Screen", this, &TerminalWidget::clearScreen);
    menu.addAction("Clear Scrollback", this, &TerminalWidget::clearScrollback);

    // Forward to parent TerminalPane for pane layout controls
    auto pane = qobject_cast<TerminalPane*>(parentWidget());
    if (pane) {
        menu.addSeparator();
        pane->populatePaneMenu(&menu);
    }

    menu.exec(event->globalPos());
}

void TerminalWidget::copySelectionToClipboard(bool clean) {
    QString selected = getSelectedText(clean);
    if (!selected.isEmpty()) {
        QClipboard* cb = QApplication::clipboard();
        cb->setText(selected, QClipboard::Clipboard);
        if (cb->supportsSelection()) {
            cb->setText(selected, QClipboard::Selection);
        }
        int lineCount = selected.count('\n') + 1;
        int charCount = selected.size();
        QString summary = (lineCount > 1)
            ? QString("Copied %1 lines (%2 characters) to clipboard").arg(lineCount).arg(charCount)
            : QString("Copied %1 characters to clipboard").arg(charCount);
        emit textCopied(summary);
    }
}

void TerminalWidget::copyVisibleScreenToClipboard() {
    QString text = getVisibleScreenText(true);
    if (!text.isEmpty()) {
        auto cb = QApplication::clipboard();
        cb->setText(text, QClipboard::Clipboard);
        if (cb->supportsSelection()) {
            cb->setText(text, QClipboard::Selection);
        }
        int lineCount = text.count('\n') + 1;
        emit textCopied(QString("Copied visible screen (%1 lines, %2 chars) to clipboard")
                        .arg(lineCount).arg(text.size()));
    }
}

void TerminalWidget::copyScrollbackBufferToClipboard() {
    QString text = getAllScrollbackText(true);
    if (!text.isEmpty()) {
        auto cb = QApplication::clipboard();
        cb->setText(text, QClipboard::Clipboard);
        if (cb->supportsSelection()) {
            cb->setText(text, QClipboard::Selection);
        }
        int lineCount = text.count('\n') + 1;
        emit textCopied(QString("Copied full buffer history (%1 lines, %2 chars) to clipboard")
                        .arg(lineCount).arg(text.size()));
    }
}

QString TerminalWidget::getSelectedText(bool clean) const {
    if (!m_hasSelection) return QString();

    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    int cols = m_parser.cols();
    int totalLines = scrollback + rows;

    if (m_selectionMode == SelectionMode::Rectangular) {
        int minLine = std::clamp(std::min(m_selectionStart.line, m_selectionEnd.line), 0, totalLines - 1);
        int maxLine = std::clamp(std::max(m_selectionStart.line, m_selectionEnd.line), 0, totalLines - 1);
        int minCol = std::clamp(std::min(m_selectionStart.col, m_selectionEnd.col), 0, cols - 1);
        int maxCol = std::clamp(std::max(m_selectionStart.col, m_selectionEnd.col), 0, cols - 1);

        QStringList lines;
        for (int lineIdx = minLine; lineIdx <= maxLine; ++lineIdx) {
            const TerminalLine* linePtr = getLineAt(lineIdx);
            if (!linePtr) {
                lines.append(QString());
                continue;
            }
            const TerminalLine& line = *linePtr;
            QString rowText;
            for (int c = minCol; c <= maxCol && c < line.size(); ++c) {
                if (line[c].hasAttribute(Attr_WideContinuation)) {
                    continue;
                }
                char32_t cp = line[c].codepoint == 0 ? ' ' : line[c].codepoint;
                if (cp < 0x10000) {
                    rowText.append(QChar(static_cast<ushort>(cp)));
                } else {
                    cp -= 0x10000;
                    rowText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                    rowText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
                }
            }
            if (clean) {
                while (rowText.endsWith(' ')) {
                    rowText.chop(1);
                }
            }
            lines.append(rowText);
        }
        return lines.join("\n");
    }

    BufferCoord start = m_selectionStart;
    BufferCoord end = m_selectionEnd;
    if (end < start) {
        std::swap(start, end);
    }

    start.line = std::clamp(start.line, 0, totalLines - 1);
    end.line = std::clamp(end.line, 0, totalLines - 1);
    start.col = std::clamp(start.col, 0, cols - 1);
    end.col = std::clamp(end.col, 0, cols - 1);

    QStringList lines;
    for (int lineIdx = start.line; lineIdx <= end.line; ++lineIdx) {
        const TerminalLine* linePtr = getLineAt(lineIdx);
        if (!linePtr) {
            lines.append(QString());
            continue;
        }
        const TerminalLine& line = *linePtr;
        int cStart = (lineIdx == start.line) ? start.col : 0;
        int cEnd = (lineIdx == end.line) ? end.col : (cols - 1);

        QString rowText;
        for (int c = cStart; c <= cEnd && c < line.size(); ++c) {
            if (line[c].hasAttribute(Attr_WideContinuation)) {
                continue;
            }
            char32_t cp = line[c].codepoint == 0 ? ' ' : line[c].codepoint;
            if (cp < 0x10000) {
                rowText.append(QChar(static_cast<ushort>(cp)));
            } else {
                cp -= 0x10000;
                rowText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                rowText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
            }
        }
        if (clean || lineIdx < end.line) {
            while (rowText.endsWith(' ')) {
                rowText.chop(1);
            }
        }
        lines.append(rowText);
    }

    QString text = lines.join("\n");
    return clean ? text.trimmed() : text;
}

QString TerminalWidget::getVisibleScreenText(bool clean) const {
    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    int cols = m_parser.cols();
    int startLineIndex = scrollback - m_scrollOffset;

    QStringList lines;
    for (int r = 0; r < rows; ++r) {
        int lineIdx = startLineIndex + r;
        const TerminalLine* linePtr = getLineAt(lineIdx);
        if (!linePtr) continue;
        const TerminalLine& line = *linePtr;

        QString rowText;
        for (int c = 0; c < cols && c < line.size(); ++c) {
            if (line[c].hasAttribute(Attr_WideContinuation)) continue;
            char32_t cp = line[c].codepoint == 0 ? ' ' : line[c].codepoint;
            if (cp < 0x10000) {
                rowText.append(QChar(static_cast<ushort>(cp)));
            } else {
                cp -= 0x10000;
                rowText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                rowText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
            }
        }
        if (clean) {
            while (rowText.endsWith(' ')) rowText.chop(1);
        }
        lines.append(rowText);
    }
    if (clean) {
        while (!lines.isEmpty() && lines.last().isEmpty()) {
            lines.removeLast();
        }
    }
    return lines.join("\n");
}

QString TerminalWidget::getAllScrollbackText(bool clean) const {
    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    int cols = m_parser.cols();
    int total = scrollback + rows;

    QStringList lines;
    for (int idx = 0; idx < total; ++idx) {
        const TerminalLine* linePtr = getLineAt(idx);
        if (!linePtr) continue;
        const TerminalLine& line = *linePtr;

        QString rowText;
        for (int c = 0; c < cols && c < line.size(); ++c) {
            if (line[c].hasAttribute(Attr_WideContinuation)) continue;
            char32_t cp = line[c].codepoint == 0 ? ' ' : line[c].codepoint;
            if (cp < 0x10000) {
                rowText.append(QChar(static_cast<ushort>(cp)));
            } else {
                cp -= 0x10000;
                rowText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                rowText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
            }
        }
        if (clean) {
            while (rowText.endsWith(' ')) rowText.chop(1);
        }
        lines.append(rowText);
    }
    if (clean) {
        while (!lines.isEmpty() && lines.last().isEmpty()) {
            lines.removeLast();
        }
    }
    return lines.join("\n");
}

void TerminalWidget::pasteFromClipboard() {
    QClipboard* cb = QApplication::clipboard();
    QString text = cb->text();
    if (!text.isEmpty()) {
        if (m_parser.isBracketedPasteMode()) {
            QByteArray payload = "\x1B[200~" + text.toUtf8() + "\x1B[201~";
            emit sendData(payload);
        } else {
            emit sendData(text.toUtf8());
        }
    }
}

void TerminalWidget::selectAll() {
    int scrollback = m_parser.scrollbackCount();
    int rows = m_parser.rows();
    int cols = m_parser.cols();
    int startLineIndex = scrollback - m_scrollOffset;

    m_hasSelection = true;
    m_selectionMode = SelectionMode::Character;
    m_selectionStart = BufferCoord{0, startLineIndex};
    m_selectionEnd = BufferCoord{cols - 1, startLineIndex + rows - 1};
    update();
}

void TerminalWidget::clearSelection() {
    if (m_hasSelection || m_isSelecting) {
        m_hasSelection = false;
        m_isSelecting = false;
        update();
    }
}

void TerminalWidget::clearScrollback() {
    m_parser.clearScrollback();
    m_scrollOffset = 0;
    clearSelection();
    updateScrollBar();
    update();
}

void TerminalWidget::focusInEvent(QFocusEvent* event) {
    QWidget::focusInEvent(event);
    if (m_parser.isFocusReporting()) {
        emit sendData("\x1B[I");
    }
    update();
}

void TerminalWidget::focusOutEvent(QFocusEvent* event) {
    QWidget::focusOutEvent(event);
    if (m_parser.isFocusReporting()) {
        emit sendData("\x1B[O");
    }
    update();
}

} // namespace NiceTerm

