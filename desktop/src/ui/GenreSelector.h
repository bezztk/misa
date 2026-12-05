#ifndef DESKTOP_GENRESELECTOR_H
#define DESKTOP_GENRESELECTOR_H

#include "../models/Track.h"

#include <QWidget>

class FlowLayout;
class QComboBox;
class QLineEdit;

class GenreSelector final : public QWidget {
    Q_OBJECT

public:
    GenreSelector(std::vector<MusicGenre> genres, std::vector<int> selectedIds, QWidget *parent = nullptr);
    const std::vector<int> &selectedGenreIds() const;

signals:
    void selectionChanged();

private:
    void refreshSelected();
    void refreshAvailable();

    std::vector<MusicGenre> genres;
    std::vector<int> selectedIds;
    QLineEdit *search;
    QComboBox *filter;
    FlowLayout *selectedChips;
    FlowLayout *availableChips;
};

#endif // DESKTOP_GENRESELECTOR_H
