#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include <QString>
#include <QWidget>

class QLineEdit;
class QVBoxLayout;

class ViewTemplate : public QWidget {
    Q_OBJECT

public:
    explicit ViewTemplate(const QString &searchLabel = {}, QWidget *parent = nullptr);

signals:
    void searchTextChanged(const QString &text);

protected:
    void addContentWidget(QWidget *widget);
    QString searchText() const;

private:
    QVBoxLayout *viewLayout;
    QLineEdit *searchField = nullptr;
};

#endif // DESKTOP_VIEWTEMPLATE_H
