#pragma once

#include <QFrame>
#include <QVariantAnimation>

class QSplitter;
class QToolButton;

namespace Icons {
struct Resource;
}

class CollapsiblePanel final : public QFrame {
    Q_OBJECT

public:
    enum class Side { Left, Right };

    struct Options {
        Side side;
        QString openLabel;
        QString closeLabel;
        const Icons::Resource *openIcon = nullptr;
        const Icons::Resource *closeIcon = nullptr;
        int expandedWidth = 0;
        int collapsedWidth = 0; // Zero hides the panel.
        int initialWidthPercent = 0;
    };

    CollapsiblePanel(QWidget &content, QToolButton &toggle, Options options, QWidget *parent);

    void attachToSplitter(QSplitter &splitter, QWidget &adjacentContent);
    void setAvailable(bool available);
    bool isCompact() const { return compact; }
    QSize sizeHint() const override;

signals:
    void compactChanged(bool compact);
    void expandedChanged(bool expanded);
    void splitterWidthChanged(int width);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void updateToggle();
    void transition();
    void settle();
    void setCompact(bool compact);
    void positionContent();
    void applyWidth(int width);
    int expandedWidth();
    int adjacentWidth();

    QWidget &content;
    QToolButton &toggle;
    const Options options;
    const int minimumOpenWidth;
    const int maximumOpenWidth;
    QVariantAnimation animation;
    QSplitter *splitter = nullptr;
    QWidget *adjacentContent = nullptr;
    int rememberedWidth = 0;
    int transitionWidth = 0;
    bool available = true;
    bool compact = false;
};
