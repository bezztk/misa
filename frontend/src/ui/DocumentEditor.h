#ifndef FRONTEND_DOCUMENTEDITOR_H
#define FRONTEND_DOCUMENTEDITOR_H

#include <QColor>
#include <QList>
#include <QString>
#include <QTimer>
#include <QWidget>

class QPaintEvent;
class QScrollBar;
class QTextLayout;
class MarkdownPreview;
class MarkdownSourceEdit;
class WorkspaceSplitter;

class DocumentStatus final : public QWidget {
public:
    struct Item {
        QString text;
        QColor color;
    };

    explicit DocumentStatus(QWidget *parent = nullptr);
    void setItems(const QList<Item> &items);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    int heightForWidth(int width) const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool layoutText(QTextLayout &layout, int width) const;

    QList<Item> items;
    QString text;
};

class SaveStatus : public QWidget {
public:
    enum State { Hidden, Saving, Saved, Error };

    explicit SaveStatus(QWidget *parent = nullptr);
    void setState(State newState);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    State state = Hidden;
    QString text;
    QTimer animationTimer;
    int angle = 0;
};

class DocumentEditor final : public QWidget {
    Q_OBJECT

public:
    explicit DocumentEditor(QWidget *parent = nullptr);

    [[nodiscard]] QString markdown() const;
    void setMarkdown(const QString &markdown);
    void setEditing(bool editing);

signals:
    void markdownChanged();

private:
    void syncScroll(QScrollBar *from, QScrollBar *to);

    MarkdownSourceEdit *sourceEdit;
    MarkdownPreview *preview;
    WorkspaceSplitter *splitter;
    double sourceShare;
    bool syncingScroll = false;
};

#endif // FRONTEND_DOCUMENTEDITOR_H
