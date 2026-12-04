#ifndef DESKTOP_ENTRYLINK_H
#define DESKTOP_ENTRYLINK_H

#include <QPushButton>

class EntryLink : public QPushButton {
    Q_OBJECT

public:
    enum class Presentation { Compact, Row, IndentedRow };

    EntryLink(const QIcon &icon, const QString &title, Presentation presentation, QWidget *parent);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    static void closeParentDialogs(QWidget *source);

signals:
    void menuRequested(const QPoint &globalPosition);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    const QString title;
};

#endif // DESKTOP_ENTRYLINK_H
