#include "DocumentEditor.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"

#include <QAbstractTextDocumentLayout>
#include <QFontDatabase>
#include <QPaintEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSettings>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextEdit>
#include <QTextLayout>
#include <QTextTable>
#include <QtMath>
#include <QVBoxLayout>

#include <utility>

namespace {

QFont pixelFont(QFont font, const char *size) {
    font.setPixelSize(Theme::metric(size));
    return font;
}

class MarkdownHighlighter final : public QSyntaxHighlighter {
public:
    explicit MarkdownHighlighter(QTextDocument *document) : QSyntaxHighlighter(document) {}

protected:
    void highlightBlock(const QString &text) override {
        static const QRegularExpression fence(R"(^ {0,3}((?:~{3,})|(?:`{3,}))(.*)$)");
        const auto fenceMatch = fence.match(text);
        const auto marker = fenceMatch.capturedView(1);
        const int fenceLength = marker.startsWith(u'~') ? -marker.size() : marker.size();

        const int previous = previousBlockState();
        if (qAbs(previous) >= 3) {
            const bool closing = qAbs(fenceLength) >= qAbs(previous)
                && (fenceLength > 0) == (previous > 0)
                && fenceMatch.capturedView(2).trimmed().isEmpty();
            setCurrentBlockState(closing ? 0 : previous);
            setFormat(0, text.size(), Theme::color(closing ? "accent" : "documentDirty"));
            return;
        }

        if (fenceMatch.hasMatch()) {
            setCurrentBlockState(fenceLength);
            setFormat(0, text.size(), Theme::color("accent"));
            return;
        }
        setCurrentBlockState(0);

        static const QRegularExpression heading(R"(^ {0,3}#{1,6}(?:\s|$))");
        if (heading.match(text).hasMatch()) {
            QTextCharFormat format;
            format.setForeground(Theme::color("accent"));
            format.setFontWeight(Theme::fontWeight("fontWeightEmphasis"));
            setFormat(0, text.size(), format);
        }

        static const QRegularExpression markerPattern(R"(^\s*(?:>+|[-+*]|\d+[.)])(?=\s|$))");
        static const QRegularExpression emphasis(R"((\*{1,3}|_{1,3}|~~)\S.*?\1)");
        static const QRegularExpression link(R"(!?\[[^\]]*\]\([^)]+\))");
        static const QRegularExpression code(R"((`+)[^`]+\1)");
        for (const auto &[pattern, color] : {
                 std::pair{&markerPattern, "accent"}, std::pair{&emphasis, "textSecondary"},
                 std::pair{&link, "info"}, std::pair{&code, "documentDirty"}
             }) {
            for (const auto &match : pattern->globalMatch(text)) {
                setFormat(match.capturedStart(), match.capturedLength(), Theme::color(color));
            }
        }
    }
};

class LineNumberArea final : public QWidget {
public:
    explicit LineNumberArea(MarkdownSourceEdit *editor);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    MarkdownSourceEdit *editor;
};

} // namespace

class MarkdownSourceEdit final : public QPlainTextEdit {
public:
    explicit MarkdownSourceEdit(QWidget *parent)
        : QPlainTextEdit(parent), lineNumbers(new LineNumberArea(this)) {
        setFont(pixelFont(QFontDatabase::systemFont(QFontDatabase::FixedFont), "fontDocumentSource"));
        setMinimumWidth(Theme::metric("documentPaneMinWidth"));
        setAccessibleName(tr("Markdown-Quelltext"));
        setPlaceholderText(tr("Dokument bearbeiten …"));
        setFrameShape(QFrame::NoFrame);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        document()->setDocumentMargin(Theme::metric("spaceMd"));
        new MarkdownHighlighter(document());

        connect(this, &QPlainTextEdit::blockCountChanged, this, [this] { layoutLineNumbers(); });
        connect(this, &QPlainTextEdit::updateRequest, lineNumbers, qOverload<>(&QWidget::update));
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] { highlightCurrentLine(); });
        layoutLineNumbers();
        highlightCurrentLine();
    }

    void paintLineNumbers(const QRect &dirty) {
        QPainter painter(lineNumbers);
        painter.fillRect(dirty, Theme::color("surfaceRaised"));
        painter.setFont(font());
        painter.setPen(Theme::color("textDisabled"));

        const int inset = Theme::metric("spaceSm");
        const QTextBlock current = textCursor().block();
        for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const QRectF bounds = blockBoundingGeometry(block).translated(contentOffset());
            if (bounds.top() > dirty.bottom()) {
                break;
            }
            if (bounds.bottom() >= dirty.top() && block.isVisible()) {
                const QRectF lineRect = block.layout()->lineAt(0).rect().translated(bounds.topLeft());
                painter.setPen(Theme::color(block == current ? "textPrimary" : "textDisabled"));
                painter.drawText(QRectF(0, lineRect.top(), lineNumbers->width() - inset, lineRect.height()),
                                 Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
            }
        }
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QPlainTextEdit::resizeEvent(event);
        layoutLineNumbers();
    }

private:
    void layoutLineNumbers() {
        const int digits = QString::number(blockCount()).size();
        const int width = 2 * Theme::metric("spaceSm") + digits * fontMetrics().horizontalAdvance(u'9');
        if (viewportMargins().left() != width) {
            setViewportMargins(width, 0, 0, 0);
        }
        const QRect area = contentsRect();
        lineNumbers->setGeometry(area.left(), area.top(), width, viewport()->height());
        lineNumbers->update();
    }

    void highlightCurrentLine() {
        QTextEdit::ExtraSelection selection;
        selection.format.setBackground(Theme::color("surfaceRaised"));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        setExtraSelections({selection});
        lineNumbers->update();
    }

    LineNumberArea *lineNumbers;
};

LineNumberArea::LineNumberArea(MarkdownSourceEdit *editor) : QWidget(editor), editor(editor) {}

void LineNumberArea::paintEvent(QPaintEvent *event) {
    editor->paintLineNumbers(event->rect());
}

class MarkdownPreview final : public QTextEdit {
public:
    explicit MarkdownPreview(QWidget *parent) : QTextEdit(parent) {
        setReadOnly(true);
        setAccessibleName(tr("Gerenderter Markdown-Inhalt"));
        setFont(pixelFont(QFont(Theme::value("fontFamily")), "fontDocumentReading"));
        setFrameShape(QFrame::NoFrame);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        setMinimumWidth(Theme::metric("documentPaneMinWidth"));
        document()->setIndentWidth(Theme::metric("spaceXl"));
    }

    void renderMarkdown(const QString &markdown) {
        document()->setLayoutEnabled(false);
        setMarkdown(markdown);

        const int headingSizes[] = {
            Theme::metric("fontDocumentTitle"), Theme::metric("fontDocumentHeading"),
            Theme::metric("fontSection"), Theme::metric("fontTitle"),
            Theme::metric("fontDocumentReading"), Theme::metric("fontBody")
        };
        const int lineHeight = Theme::metric("documentReadingLineHeight");
        const int paragraphSpace = Theme::metric("spaceMd");
        const int smallSpace = Theme::metric("spaceXs");
        const int quoteInset = Theme::metric("spaceLg");

        for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
            QTextCursor cursor(block);
            QTextBlockFormat format = block.blockFormat();
            const int heading = format.headingLevel();
            const bool code = format.hasProperty(QTextFormat::BlockCodeLanguage);
            const int quote = format.intProperty(QTextFormat::BlockQuoteLevel);
            const bool inTable = cursor.currentTable() != nullptr;
            const bool inList = block.textList() != nullptr;

            format.setLineHeight(lineHeight, QTextBlockFormat::MinimumHeight);
            const int spacing = (inTable || code) ? 0 : inList ? smallSpace : paragraphSpace;
            format.setTopMargin(heading > 0 && block.blockNumber() > 0 ? quoteInset : spacing);
            format.setBottomMargin(spacing);
            if (quote > 0) {
                format.setLeftMargin(quote * quoteInset);
                format.setRightMargin(0);
            }
            if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
                format.setBackground(Theme::color("borderSubtle"));
            } else if (code) {
                format.setBackground(Theme::color("surfaceRaised"));
                format.setLeftMargin(format.leftMargin() + smallSpace);
                format.setNonBreakableLines(false);
            }
            cursor.setBlockFormat(format);

            QList<QTextLayout::FormatRange> ranges;
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto fragment = it.fragment();
                QTextCharFormat character = fragment.charFormat();
                if (character.isImageFormat()) {
                    auto image = character.toImageFormat();
                    image.setMaximumWidth(QTextLength(QTextLength::PercentageLength, 100));
                    character = image;
                } else if (heading > 0) {
                    character.clearProperty(QTextFormat::FontSizeAdjustment);
                    character.setProperty(QTextFormat::FontPixelSize, headingSizes[heading - 1]);
                    character.setFontWeight(Theme::fontWeight("fontWeightEmphasis"));
                } else {
                    continue;
                }
                ranges.append({fragment.position(), fragment.length(), character});
            }
            for (const auto &range : ranges) {
                cursor.setPosition(range.start);
                cursor.setPosition(range.start + range.length, QTextCursor::KeepAnchor);
                cursor.setCharFormat(range.format);
            }
        }

        for (auto *frame : document()->rootFrame()->childFrames()) {
            if (auto *table = qobject_cast<QTextTable *>(frame)) {
                auto format = table->format();
                format.setCellPadding(Theme::metric("spaceSm"));
                format.setCellSpacing(0);
                format.setBorder(Theme::metric("borderWidth"));
                format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
                format.setBorderBrush(Theme::color("borderSubtle"));
                table->setFormat(format);
            }
        }
        document()->setLayoutEnabled(true);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        const int available = maximumViewportSize().width() + viewportMargins().left()
            + viewportMargins().right();
        const int maxWidth = Theme::metric("documentReadingWidth");
        const int inset = qMax(0, (available - maxWidth) / 2);
        if (viewportMargins().left() != inset) {
            setViewportMargins(inset, 0, inset, 0);
        }
        const int padding = qBound(Theme::metric("spaceSm"), available / 24, Theme::metric("spaceXl"));
        document()->setDocumentMargin(padding);
        QTextEdit::resizeEvent(event);
    }

    void paintEvent(QPaintEvent *event) override {
        QTextEdit::paintEvent(event);
        QPainter painter(viewport());
        painter.setClipRect(event->rect());

        const int inset = Theme::metric("spaceLg") / 2;
        const int lineWidth = Theme::metric("accentBorderWidth");
        const auto color = Theme::color("borderControl");
        auto *layout = document()->documentLayout();
        const QPoint scrollOffset(horizontalScrollBar()->value(), verticalScrollBar()->value());
        QTextBlock block = cursorForPosition(QPoint(0, event->rect().top())).block();
        if (block.previous().isValid()) {
            block = block.previous();
        }
        for (; block.isValid(); block = block.next()) {
            const QRectF bounds = layout->blockBoundingRect(block).translated(-scrollOffset);
            if (bounds.top() > event->rect().bottom()) {
                break;
            }
            if (block.blockFormat().hasProperty(QTextFormat::BlockQuoteLevel)) {
                painter.fillRect(QRectF(bounds.left() - inset, bounds.top(), lineWidth, bounds.height()), color);
            }
        }
    }
};

DocumentStatus::DocumentStatus(QWidget *parent) : QWidget(parent) {
    setFont(pixelFont(font(), "fontCaption"));
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void DocumentStatus::setItems(const QList<Item> &newItems) {
    items = newItems;
    QStringList parts;
    for (const auto &item : items) {
        parts.append(item.text);
    }
    text = parts.join(" · ");
    setAccessibleName(text);
    setToolTip(text);
    updateGeometry();
    update();
}

QSize DocumentStatus::sizeHint() const {
    QFont emphasis = font();
    emphasis.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    return {QFontMetrics(emphasis).horizontalAdvance(text), fontMetrics().lineSpacing()};
}

QSize DocumentStatus::minimumSizeHint() const {
    return {fontMetrics().horizontalAdvance(u'…'), fontMetrics().lineSpacing()};
}

bool DocumentStatus::layoutText(QTextLayout &layout, const int width) const {
    QList<QTextLayout::FormatRange> formats;
    int offset = 0;
    for (const auto &item : items) {
        QTextCharFormat format;
        format.setForeground(item.color);
        format.setFontWeight(Theme::fontWeight("fontWeightEmphasis"));
        formats.append({offset, static_cast<int>(item.text.size()), format});
        offset += item.text.size() + 3;
    }
    layout.setFormats(formats);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);

    layout.beginLayout();
    bool elided = false;
    for (int i = 0; i < 2; ++i) {
        auto line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(width);
        line.setPosition(QPointF(0, i * fontMetrics().lineSpacing()));
        if (i == 1 && line.textStart() + line.textLength() < text.size()) {
            line.setLineWidth(qMax(0, width - fontMetrics().horizontalAdvance(u'…')));
            elided = true;
        }
    }
    layout.endLayout();
    return elided;
}

int DocumentStatus::heightForWidth(const int width) const {
    QTextLayout layout(text, font());
    layoutText(layout, width);
    return qMax(1, layout.lineCount()) * fontMetrics().lineSpacing();
}

void DocumentStatus::paintEvent(QPaintEvent *) {
    QTextLayout layout(text, font());
    const bool elided = layoutText(layout, width());
    const int top = (height() - layout.lineCount() * fontMetrics().lineSpacing()) / 2;

    QPainter painter(this);
    painter.setFont(font());
    painter.setPen(Theme::color("textSecondary"));
    layout.draw(&painter, QPointF(0, top));
    if (elided) {
        const auto line = layout.lineAt(1);
        const int x = qMin(qCeil(line.naturalTextWidth()), width() - fontMetrics().horizontalAdvance(u'…'));
        painter.drawText(QPointF(x, top + line.y() + line.ascent()), QStringLiteral("…"));
    }
}

SaveStatus::SaveStatus(QWidget *parent) : QWidget(parent) {
    setFont(pixelFont(font(), "fontCaption"));
    connect(&animationTimer, &QTimer::timeout, this, [this] {
        angle = (angle + 30) % 360;
        update();
    });
}

void SaveStatus::setState(const State newState) {
    state = newState;
    switch (state) {
        case Saving:
            text = "Wird synchronisiert …";
            animationTimer.start(80);
            break;
        case Saved:
            text = "Synchronisiert";
            animationTimer.stop();
            break;
        case Error:
            text = "Synchronisierung fehlgeschlagen";
            animationTimer.stop();
            break;
        case Hidden:
            text.clear();
            animationTimer.stop();
            break;
    }
    setAccessibleName(text);
    setToolTip(text);
    updateGeometry();
    update();
}

QSize SaveStatus::sizeHint() const {
    int width = fontMetrics().horizontalAdvance(text);
    if (state == Saving) {
        width += Theme::metric("iconSmall") + Theme::metric("spaceXs");
    }
    return {width, fontMetrics().lineSpacing()};
}

QSize SaveStatus::minimumSizeHint() const {
    return {Theme::metric("iconSmall"), fontMetrics().lineSpacing()};
}

void SaveStatus::paintEvent(QPaintEvent *) {
    if (state == Hidden) {
        return;
    }

    QPainter painter(this);
    painter.setFont(font());
    const bool compact = width() < sizeHint().width();
    if (state == Saving) {
        painter.setRenderHint(QPainter::Antialiasing);
        const int iconSize = Theme::metric("iconSmall");
        const int penWidth = Theme::metric("accentBorderWidth");
        const int left = width() - (compact ? iconSize : sizeHint().width());
        QPen pen(Theme::color("documentDirty"), penWidth);
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        painter.drawArc(QRect(left + 1, (height() - iconSize) / 2 + 1,
                              iconSize - penWidth, iconSize - penWidth),
                        (90 - angle) * 16, 270 * 16);
        if (compact) {
            return;
        }
    } else {
        painter.setPen(Theme::color(state == Saved ? "success" : "error"));
    }
    const QString label = compact ? (state == Saved ? "✓" : "!") : text;
    painter.drawText(rect(), Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, label);
}

DocumentEditor::DocumentEditor(QWidget *parent)
    : QWidget(parent), splitter(new WorkspaceSplitter(Qt::Horizontal, this)),
      sourceShare(QSettings("Misa", "misa").value("document/sourceShare", 0.5).toDouble()) {
    sourceEdit = new MarkdownSourceEdit(splitter);
    preview = new MarkdownPreview(splitter);
    splitter->addWidget(sourceEdit);
    splitter->addWidget(preview);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    sourceEdit->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(splitter);

    connect(splitter, &QSplitter::splitterMoved, this, [this] {
        const auto sizes = splitter->sizes();
        sourceShare = double(sizes[0]) / (sizes[0] + sizes[1]);
        QSettings("Misa", "misa").setValue("document/sourceShare", sourceShare);
    });

    auto *sourceScroll = sourceEdit->verticalScrollBar();
    auto *previewScroll = preview->verticalScrollBar();
    connect(sourceScroll, &QScrollBar::valueChanged, this, [this, sourceScroll, previewScroll] {
        syncScroll(sourceScroll, previewScroll);
    });
    connect(previewScroll, &QScrollBar::valueChanged, this, [this, sourceScroll, previewScroll] {
        syncScroll(previewScroll, sourceScroll);
    });
    connect(sourceEdit, &QPlainTextEdit::textChanged, this, [this, previewScroll] {
        if (syncingScroll) {
            return;
        }
        const QScopedValueRollback guard(syncingScroll, true);
        const int position = previewScroll->value();
        preview->renderMarkdown(markdown());
        previewScroll->setValue(position);
        emit markdownChanged();
    });
}

QString DocumentEditor::markdown() const {
    QString text = sourceEdit->document()->toRawText();
    return text.replace(QChar::ParagraphSeparator, u'\n');
}

void DocumentEditor::setMarkdown(const QString &markdown) {
    const QScopedValueRollback guard(syncingScroll, true);
    sourceEdit->setPlainText(markdown);
    preview->renderMarkdown(markdown);
}

void DocumentEditor::setEditing(const bool editing) {
    if (editing == !sourceEdit->isHidden()) {
        return;
    }

    auto *previewScroll = preview->verticalScrollBar();
    {
        const QScopedValueRollback guard(syncingScroll, true);
        const auto anchor = preview->cursorForPosition(QPoint(0, 0));
        const int anchorTop = preview->cursorRect(anchor).top();
        const bool atTop = previewScroll->value() == 0;

        sourceEdit->setVisible(editing);
        splitter->refresh();
        if (editing) {
            const int available = splitter->width() - splitter->handleWidth();
            const int sourceWidth = qRound(available * sourceShare);
            splitter->setSizes({sourceWidth, available - sourceWidth});
            sourceEdit->setFocus();
        }

        previewScroll->setValue(atTop ? 0 : previewScroll->value() + preview->cursorRect(anchor).top() - anchorTop);
    }
    if (editing) {
        syncScroll(previewScroll, sourceEdit->verticalScrollBar());
    }
}

void DocumentEditor::syncScroll(QScrollBar *from, QScrollBar *to) {
    if (syncingScroll || sourceEdit->isHidden() || from->maximum() == 0) {
        return;
    }
    const QScopedValueRollback guard(syncingScroll, true);
    to->setValue(qRound(double(from->value()) * to->maximum() / from->maximum()));
}
