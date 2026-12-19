#pragma once

#include "../models/Fitness.h"

#include <QBuffer>
#include <QCache>
#include <QMovie>
#include <QPixmap>
#include <QSet>
#include <QWidget>

class ApiClient;
class CatalogGrid;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QTabBar;
class WorkoutPlanView;
class QVBoxLayout;

class FitnessView final : public QWidget {
    Q_OBJECT

public:
    explicit FitnessView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openWorkoutPlan(int planId);

signals:
    void videoRequested(int assetId, const QString &title);

private:
    struct TagGroup {
        QWidget *section = nullptr;
        QLabel *activeCount = nullptr;
        QHash<int, QPushButton *> buttons;
        QSet<int> selected;
    };

    void showExerciseMenu(const QPoint &position);
    void addTags(QVBoxLayout &sidebar, TagGroup &group, const QString &title, const QHash<int, QString> &values);
    static void updateTags(const TagGroup &group, const QSet<int> &available);
    void updateFilters();
    void openExercise(int exerciseId, const QString &name);
    void closeExercise();
    QPixmap thumbnail(int assetId);

    ApiClient &apiClient;
    FitnessCatalog catalog;
    QTabBar *tabs;
    WorkoutPlanView *workoutPlans;
    TagGroup equipment;
    TagGroup targets;
    TagGroup secondaryMuscles;
    QListWidget *bodyParts;
    CatalogGrid *cards;
    QLineEdit *search;
    QLabel *exerciseCount;
    QLabel *cardsNotice;
    QScrollArea *detail;
    QLabel *detailName;
    QLabel *detailNotice;
    QWidget *detailFacts;
    QLabel *detailTarget;
    QLabel *detailMuscleGroup;
    QLabel *detailSecondary;
    QWidget *instructionSection;
    QLabel *instructions;
    QWidget *animationPreview;
    QBuffer animationBuffer;
    QMovie animation;
    QCache<int, QPixmap> thumbnails{256};
    QSet<int> thumbnailRequests;
    int activeExerciseId = 0;
    quint64 detailRevision = 0;
};
