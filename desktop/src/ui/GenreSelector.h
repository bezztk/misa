#ifndef DESKTOP_GENRESELECTOR_H
#define DESKTOP_GENRESELECTOR_H

#include "../models/Track.h"

#include <QHash>
#include <QList>
#include <QWidget>

class FlowLayout;
class QLineEdit;
class QToolButton;

class GenreSelector final : public QWidget {
    Q_OBJECT

public:
    GenreSelector(std::vector<MusicGenre> genres, std::vector<int> selectedIds, QWidget *parent = nullptr);
    const std::vector<int> &selectedGenreIds() const;
    void setGenres(std::vector<MusicGenre> updatedGenres);

signals:
    void selectionChanged();

private:
    void updateSelection();
    void refreshSelected();
    void refreshAvailable();
    int groupIndex(const MusicGenre &genre) const;

    std::vector<MusicGenre> genres;
    std::vector<int> selectedIds;
    QHash<int, int> groupByParentId;
    QList<QToolButton *> groupFilters;
    QLineEdit *search;
    FlowLayout *selectedChips;
    FlowLayout *availableChips;
};

#endif // DESKTOP_GENRESELECTOR_H
