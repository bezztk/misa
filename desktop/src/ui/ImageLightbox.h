#ifndef DESKTOP_IMAGELIGHTBOX_H
#define DESKTOP_IMAGELIGHTBOX_H

#include <QDialog>
#include <QPixmap>

class ImageLightbox final : public QDialog {
public:
    explicit ImageLightbox(QWidget &parent, const QString &caption = {});
    void setPixmap(const QPixmap &pixmap);
    bool playGif(const QString &file);
    int exec() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void fitToParent();
    QRect imageFrame() const;

    QPixmap image;
    QString caption;
    bool pressedOutside = false;
};

#endif // DESKTOP_IMAGELIGHTBOX_H
