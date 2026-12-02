#ifndef DESKTOP_GENRESELECTOR_H
#define DESKTOP_GENRESELECTOR_H

#include "../models/Track.h"

#include <QWidget>

class QComboBox;
class QGridLayout;
class QLineEdit;
class QScrollArea;

class GenreSelector final : public QWidget {
public:
    GenreSelector(std::vector<MusicGenre> genres, std::vector<int> selectedIds, QWidget *parent = nullptr);
    const std::vector<int> &selectedGenreIds() const;

private:
    void refreshSelected();
    void refreshAvailable();

    std::vector<MusicGenre> genres;
    std::vector<int> selectedIds;
    QLineEdit *search;
    QComboBox *filter;
    QScrollArea *selectedArea;
    QScrollArea *availableArea;
    QGridLayout *selectedCards;
    QGridLayout *availableCards;
};

#endif // DESKTOP_GENRESELECTOR_H
