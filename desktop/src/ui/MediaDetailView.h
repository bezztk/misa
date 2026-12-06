#ifndef DESKTOP_MEDIADETAILVIEW_H
#define DESKTOP_MEDIADETAILVIEW_H

#include "../models/Media.h"

#include <QScrollArea>

class ApiClient;
class MediaDescription;
class MediaGallery;
class MediaImage;
class MediaSeriesView;
class QBoxLayout;
class QComboBox;
class QFormLayout;
class QLabel;
class QLayout;
class MediaDetailHero;
class QPushButton;
class QToolButton;
class QWidget;

class MediaDetailView final : public QScrollArea {
    Q_OBJECT

public:
    explicit MediaDetailView(ApiClient &apiClient, QWidget *parent = nullptr);
    void setMedia(const Media &media);

signals:
    void backRequested();

private:
    void resizeEvent(QResizeEvent *event) override;
    void setRating(std::optional<MediaRating> value);
    void updateLayout();
    void updateColumnDivider();
    void updateKeywords();
    void updateMetadata();
    void updateNote();
    void openNoteDialog(ApiClient &apiClient);

    Media media{};
    MediaDetailHero *hero;
    QBoxLayout *heading = nullptr;
    QBoxLayout *actions;
    QBoxLayout *actionControls;
    QBoxLayout *columns;
    QWidget *primaryColumn;
    QWidget *columnDivider;
    QWidget *detailsColumn;
    MediaImage *cover;
    QLabel *title;
    QLabel *originalTitle;
    QLabel *facts;
    QLayout *genres;
    MediaDescription *description;
    QLabel *tmdbRating;
    QComboBox *watchStatus;
    QComboBox *rating;
    QPushButton *trailer;
    QToolButton *noteButton;
    MediaSeriesView *series;
    QWidget *noteSection;
    QLabel *noteText;
    QWidget *gallerySection;
    MediaGallery *gallery;
    QWidget *metadataSection;
    QFormLayout *metadata;
    QWidget *keywordSection;
    QLayout *keywords;
    QToolButton *moreKeywords;
    int backdropRequestId = 0;
    int statusRequestId = 0;
    int statusEntityId = 0;
    int pendingWatchStatus = 0;
    int personalRequestId = 0;
    int personalEntityId = 0;
    QString pendingNotes;
    int ratingUpdateEntityId = 0;
    std::optional<MediaRating> savedRating;
};

#endif // DESKTOP_MEDIADETAILVIEW_H
