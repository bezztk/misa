#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include <QIcon>
#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>

class QLineEdit;
class QVBoxLayout;

class ViewTemplate : public QWidget {
    Q_OBJECT

public:
    struct ToolbarAction {
        enum class Placement { Direct, Menu };

        QString label;
        std::function<void()> run;
        QIcon icon = {};
        Placement placement = Placement::Menu;
    };

    explicit ViewTemplate(const QString &searchLabel = {},
                          std::initializer_list<ToolbarAction> actions = {}, QWidget *parent = nullptr);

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
