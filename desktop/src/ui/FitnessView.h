#pragma once

#include "ViewTemplate.h"
#include "../models/Fitness.h"

#include <QBuffer>
#include <QCache>
#include <QMovie>
#include <QPixmap>
#include <QSet>

class ApiClient;
class CatalogGrid;
class QLabel;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class WorkoutPlanView;
class QVBoxLayout;
class SidebarNavigation;

class FitnessView final : public ViewTemplate {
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

    void createWorkoutPlan();
    void showExerciseMenu(const QPoint &position);
    void addTags(QVBoxLayout &filters, TagGroup &group, const QString &title, const QHash<int, QString> &values);
    static void updateTags(const TagGroup &group, const QSet<int> &available);
    void updateFilters();
    void openExercise(int exerciseId, const QString &name);
    void closeExercise();
    QPixmap thumbnail(int assetId);

    ApiClient &apiClient;
    FitnessCatalog catalog;
    QStackedWidget *pages;
    QWidget *catalogPage;
    WorkoutPlanView *workoutPlans;
    TagGroup equipment;
    TagGroup targets;
    TagGroup secondaryMuscles;
    SidebarNavigation *bodyParts;
    CatalogGrid *cards;
    QString catalogStatus;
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
