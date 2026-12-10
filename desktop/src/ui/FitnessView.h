#pragma once

#include "../models/Fitness.h"

#include <QBuffer>
#include <QCache>
#include <QMovie>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

class FitnessView final : public QWidget {
public:
    explicit FitnessView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    struct TagGroup {
        QWidget *section = nullptr;
        QHash<int, QPushButton *> buttons;
        QSet<int> selected;
    };

    void addTags(QVBoxLayout &sidebar, TagGroup &group, const QString &title, const QHash<int, QString> &values);
    static void updateTags(const TagGroup &group, const QSet<int> &available);
    void updateFilters();
    void openExercise(const QListWidgetItem *item);
    void closeExercise();
    QPixmap thumbnail(int assetId);

    ApiClient &apiClient;
    FitnessCatalog catalog;
    TagGroup equipment;
    TagGroup targets;
    TagGroup secondaryMuscles;
    QListWidget *bodyParts;
    QListWidget *cards;
    QLabel *cardsNotice;
    QScrollArea *detail;
    QLabel *detailName;
    QLabel *detailNotice;
    QLabel *instructions;
    QLabel *animationLabel;
    QLabel *credit;
    QBuffer animationBuffer;
    QMovie animation;
    QCache<int, QPixmap> thumbnails{256};
    QSet<int> thumbnailRequests;
    int activeExerciseId = 0;
    quint64 detailRevision = 0;
};
