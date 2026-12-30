#ifndef DESKTOP_VIEWTEMPLATE_H
#define DESKTOP_VIEWTEMPLATE_H

#include <QIcon>
#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>

class QAction;
class QHBoxLayout;
class QLineEdit;
class QMenu;
class QVBoxLayout;

class ViewTemplate : public QWidget {
    Q_OBJECT

public:
    struct ToolbarAction {
        QString label;
        std::function<void()> run;
        QIcon icon = {};
    };

    explicit ViewTemplate(const QString &searchLabel = {},
                          std::initializer_list<ToolbarAction> actions = {}, QWidget *parent = nullptr);

signals:
    void searchTextChanged(const QString &text);

protected:
    void addContentWidget(QWidget *widget);
    void addToolbarAction(QAction &action);
    void addFilterPanel(QWidget *widget);
    void clearSearch();
    QString searchText() const;

private:
    QHBoxLayout &ensureToolbar();

    QVBoxLayout *viewLayout;
    QHBoxLayout *bodyLayout;
    QVBoxLayout *contentLayout;
    QHBoxLayout *toolbarLayout = nullptr;
    QMenu *actionsMenu = nullptr;
    QLineEdit *searchField = nullptr;
};

#endif // DESKTOP_VIEWTEMPLATE_H
