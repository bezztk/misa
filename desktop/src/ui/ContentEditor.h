#ifndef DESKTOP_CONTENTEDITOR_H
#define DESKTOP_CONTENTEDITOR_H

#include <QPlainTextEdit>

class ApiClient;
class QKeyEvent;

class ContentEditor final : public QPlainTextEdit {
public:
    explicit ContentEditor(ApiClient &apiClient, const QString &text = {}, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void insertEntityReference();

    ApiClient &apiClient;
};

#endif // DESKTOP_CONTENTEDITOR_H
