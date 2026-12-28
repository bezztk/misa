#ifndef DESKTOP_APICLIENT_H
#define DESKTOP_APICLIENT_H
#include "../models/Task.h"
#include "../models/Context.h"
#include "../models/Flashcard.h"
#include "../models/Metadata.h"
#include "../models/Person.h"
#include "../models/DomainNode.h"
#include "../models/Document.h"
#include "../models/CalendarEntry.h"
#include "../models/EntityFieldVersion.h"
#include "../models/Comment.h"
#include "../models/Idea.h"
#include "../models/Journal.h"
#include "../models/Language.h"
#include "../models/Dance.h"
#include "../models/Fitness.h"
#include "../models/Food.h"
#include "../models/Recipe.h"
#include "../models/Book.h"
#include "../models/TextEntry.h"
#include "../models/Media.h"
#include "../models/MediaAsset.h"
#include "../models/Artwork.h"
#include "../models/Track.h"
#include "../models/Rss.h"
#include "../models/Routine.h"
#include "../models/Source.h"
#include "../models/FileEntry.h"
#include "../models/ShortTermLearning.h"
#include "../models/Product.h"
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QQueue>

#include <functional>

class QJsonArray;
class QJsonDocument;
class QNetworkReply;
struct EpubImport;

class ApiClient : public QObject {
    Q_OBJECT

signals:
    void metadataReceived();
    void requestFailed(const QString& message);
    void playbackEventsFlushed();
    void taskReceived(const std::vector<Task>& tasks);
    void personsReceived(const std::vector<Person> &persons);
    void personsChanged();
    void tasksLoadFailed();
    void taskCreated();
    void taskUpdated();
    void taskDeleted();
    void contextsReceived(const std::vector<Context> &contexts);
    void contextsChanged();
    void goalsChanged();
    void calendarEntriesReceived(const std::vector<CalendarEntry>& entries);
    void calendarEntryCreated();
    void calendarEntryUpdated();
    void calendarEntryDeleted();
    void routinesReceived(const std::vector<Routine> &routines);
    void routineCreated();
    void routinesChanged();
    void systemRoutineTypesReceived(const std::vector<SystemRoutineType> &types);
    void routineExecutionsGenerated();
    void routineFeatureRequested(const QString &key, int workoutPlanId);
    void workoutPlanCreated(int planId);
    void workoutPlansChanged();
    void workoutPlanExercisesChanged(int planId);
    void mediaAssetsChanged();
    void taskOpenRequested(int id);
    void calendarEntryOpenRequested(int id);
    void ideaOpenRequested(int id);
    void personOpenRequested(int id);
    void contextOpenRequested(int id);
    void domainNodeOpenRequested(int id, const QString &title);
    void ideasReceived(const std::vector<Idea>& ideas);
    void ideaCreated();
    void ideaUpdated();
    void ideaDeleted();
    void mediaReceived(int requestId, const std::vector<Media> &media);
    void mediaLoadFailed(int requestId);
    void mediaImported(int requestId);
    void mediaDeleted();
    void mediaImportFailed(int requestId, const QString &message);
    void musicChanged();
    void mediaSeasonsReceived(int requestId, const std::vector<MediaSeason> &seasons);
    void mediaEpisodesReceived(int requestId, const std::vector<MediaEpisode> &episodes);
    void mediaSeriesProgressReceived(int requestId, const MediaSeriesProgress &progress);
    void mediaDetailsLoadFailed(int requestId);
    void mediaPersonalDataUpdateFinished(int requestId, bool successful);
    void mediaWatchedUpdateFinished(int requestId, int entityId, int seasonId, bool successful);
    void mediaRatingUpdateFinished(int entityId, std::optional<MediaRating> rating, bool successful);
    void flashcardsReceived(const std::vector<FlashcardReviewQueueItem>& flashcards);
    void dueFlashcardCountReceived(int count);
    void dueFlashcardsLoadFailed();
    void flashcardSessionsReceived(const std::vector<FlashcardSession> &sessions);
    void flashcardRated();
    void flashcardRatingFailed();
    void nodeFlashcardsReceived(int nodeId, const std::vector<Flashcard>& flashcards);
    void nodeFlashcardsChanged(int nodeId);
    void flashcardsChanged();
    void flashcardCreated();
    void flashcardUpdated();
    void nodeSourcesReceived(int nodeId, const std::vector<Source> &sources);
    void domainTreeReceived(
        const std::vector<MetadataItem>& domains,
        const std::vector<DomainNode>& nodes
    );
    void domainUpdated(const MetadataItem& domain);
    void domainNodeCreated(const DomainNode& node);
    void domainNodeFieldUpdated(int nodeId, DomainNodeField field, const QJsonValue& value);
    void domainNodeContextUpdated(int nodeId, std::optional<int> contextId);
    void pursuitUpdated(int nodeId, const PursuitGoals &goals);
    void domainNodeDeleted(int nodeId);
    void documentCreated(const Document& document);
    void documentCreationFailed(int nodeId);
    void documentReceived(const Document& document);
    void documentLoadFailed(int nodeId);
    void documentUpdated(int nodeId, bool successful);
    void documentDeleted(int nodeId);
    void documentVersionsReceived(
        int nodeId,
        const std::vector<DocumentVersion>& versions
    );
    void documentVersionsLoadFailed(int nodeId);
    void documentVersionRestored(const Document& document);
    void documentVersionRestoreFailed(int nodeId);
    void entityFieldVersionsReceived(
        int entityId,
        const std::vector<EntityFieldVersion>& versions
    );
    void entityFieldVersionsLoadFailed(int entityId);
    void commentCreated(int entityId, const Comment& comment);
    void commentUpdated(const Comment& comment);
    void commentDeleted(int id);
    void rssFeedsReceived(const std::vector<RssFeed>& feeds);
    void rssEntriesReceived(const std::vector<RssEntry>& entries);
    void rssFeedCreated();
    void rssFeedUpdated();
    void rssFeedDeleted();
    void rssFeedsRefreshed();
    void rssFeedEntriesRead();
    void rssEntryUpdated();
    void sourcesReceived(const std::vector<Source> &sources);
    void sourcesChanged();
    void sourceCategoriesReceived(const std::vector<SourceCategory> &categories);
    void sourceCategoriesChanged();
    void textEntriesReceived(const std::vector<TextEntry> &entries,
                                 const std::vector<TextCategory> &categories);
    void textEntriesChanged();
    void journalEntriesChanged();
    void expressionsChanged();
    void expressionReplacementsChanged();
    void journalPromptAppearanceChanged();
    void booksChanged();
    void bookMetadataChanged(int id, const QString &title, const QString &author);

public:
    using LoadFinished = std::function<void(bool)>;
    using DecisionJournalFinished = std::function<void(bool, int, const QJsonDocument &)>;

    explicit ApiClient(QObject *parent = nullptr);
    void checkServer(LoadFinished finished);
    void requestDecisionJournal(const QString &path, const QByteArray &method, const QJsonObject &body,
                                QObject &context, DecisionJournalFinished finished);
    void requestExperiment(const QString &path, const QByteArray &method, const QJsonObject &body,
                           QObject &context, DecisionJournalFinished finished);
    void requestSelfImage(const QString &path, const QByteArray &method, const QJsonObject &body,
                          QObject &context, DecisionJournalFinished finished);
    const Metadata& metadata() const;
    const std::vector<Context> &contexts() const;
    void getMetadata(LoadFinished finished = {});
    void getTasks(LoadFinished finished = {});
    void getTasks(QObject &context, std::function<void(std::optional<std::vector<Task>>)> finished);
    void getRelations(RelationSource source, int id, QObject &context,
                      std::function<void(std::optional<std::vector<EntityRelation>>)> finished);
    void createRelation(RelationSource source, int id, int targetId, RelationTargetKind targetKind,
                        TaskRelationType type, QObject &context, std::function<void(int)> finished);
    void deleteRelation(RelationSource source, int id, int relationId, QObject &context,
                        std::function<void(int)> finished);
    void getAdditionalJournalRelationTargets(QObject &context,
        std::function<void(std::optional<std::vector<RelationTarget>>)> finished);
    void getPersons();
    void getPersons(QObject &context, std::function<void(std::optional<std::vector<Person>>)> finished);
    void savePerson(const Person &person, LoadFinished finished);
    void deletePerson(int id);
    void createTask(const CreateTask& task);
    void updateTaskField(int id, TaskField field, const QJsonValue& value);
    void updateTaskRatings(const Task &task, std::optional<int> importanceId, std::optional<int> urgencyId);
    void updateTaskContexts(int id, const std::vector<int> &contextIds, const std::vector<int> &goalIds);
    void deleteTask(int id);
    void getContexts(LoadFinished finished = {});
    void createContext(const QString &title, const IconAppearance &icon);
    void updateContext(int id, const QString &title, const IconAppearance &icon);
    void deleteContext(int id);
    void createGoal(int contextId, const QString &name, const QString &description, const QDate &deadline);
    void updateGoal(int id, const QString &name, const QString &description, const QDate &deadline);
    void setGoalCompleted(int id, bool completed);
    void getCalendarEntries();
    void createCalendarEntry(const CreateCalendarEntry& entry);
    void updateCalendarEntry(int id, const CreateCalendarEntry& entry);
    void deleteCalendarEntry(int id);
    void getRoutines();
    void getSystemRoutineTypes();
    void createRoutine(const RoutineSettings &routine);
    void updateRoutine(int id, const RoutineSettings &routine);
    void scheduleRoutineExecution(int id, const QDateTime &scheduledAt);
    void deleteRoutine(int id);
    void generateRoutineExecutions(LoadFinished finished = {});
    void getIdeas(LoadFinished finished = {});
    void createIdea(const CreateIdea& idea);
    void updateIdeaField(int id, IdeaField field, const QJsonValue& value);
    void updateIdeaContext(int id, std::optional<int> contextId, const std::vector<int> &goalIds);
    void deleteIdea(int id);
    int getMedia();
    int importMedia(const QString &url);
    void deleteMedia(int entityId);
    void getMusicTracks(QObject &context, std::function<void(const std::vector<TrackListItem> &)> received);
    void getMusicRatings(QObject &context, std::function<void(const std::vector<TrackOption> &)> received);
    void getAssignableMusicGenres(QObject &context, std::function<void(const std::vector<TrackOption> &)> received);
    void getMusicGenreParents(QObject &context, std::function<void(const std::vector<TrackOption> &)> received);
    void createMusicGenre(const QString &name, std::optional<int> parentId, LoadFinished finished);
    QNetworkReply *getTrackAudio(int id, QObject &context, std::function<void(QByteArray)> received);
    QNetworkReply *transcribeSpeech(const QByteArray &audio, QObject &context,
                                    std::function<void(const QString &text, const QString &error)> finished);
    void logPlayback(const QJsonObject &event);
    void flushPlaybackEvents(std::function<void()> finished);
    void getTrackDetails(int id, QObject &context, std::function<void(const TrackEditDetails &)> received);
    void getGenreStatistics(int trackId, const std::vector<int> &genreIds, QObject &context,
                            std::function<void(std::vector<MusicGenre>)> received);
    void updateTrack(int id, const TrackEditFields &fields, LoadFinished finished);
    void deleteTrack(int id, LoadFinished finished);
    void importMusic(const QString &url, bool useFirefoxCookies, QObject &context,
                     std::function<void(int, const QString &)> finished);
    int getMediaSeasons(int entityId);
    int getMediaEpisodes(int entityId, int seasonId);
    int getMediaSeriesProgress(int entityId);
    int updateMediaPersonalData(int entityId, const QJsonObject &fields);
    int updateMediaEpisodeWatched(int entityId, int seasonId, int episodeId, bool isWatched);
    int markMediaSeasonWatched(int entityId, int seasonId);
    void updateMediaWatchStatus(int entityId, int watchStatusId);
    void updateMediaRating(int entityId, std::optional<MediaRating> rating);
    void getRssFeeds(LoadFinished finished = {});
    void createRssFeed(const QString& url);
    void updateRssFeed(int id, const QString& title);
    void refreshRssFeed(int id);
    void refreshAllRssFeeds(LoadFinished finished = {});
    void markRssFeedRead(int id);
    void deleteRssFeed(int id);
    void getRssEntries(LoadFinished finished = {});
    void updateRssEntryRead(int id, bool isRead);
    void updateRssEntryBookmark(int id, bool isBookmarked);
    void getSources();
    void createSource(const QString &url, const QString &title, std::optional<int> categoryId);
    bool createDocumentSource(const QString &file, const QString &title, std::optional<int> categoryId);
    void updateSource(int id, const QString &title, std::optional<int> categoryId);
    void deleteSource(const Source &source);
    void getSourceCategories();
    void saveSourceCategory(int id, const QString &name);
    void deleteSourceCategory(int id);
    void getTextEntries();
    void getChapterTextEntries(int bookId, int chapterIndex, QObject &context,
                               std::function<void(QList<TextEntry>)> received);
    void getTextCategories(QObject &context, std::function<void(std::vector<TextCategory>)> received);
    void saveTextEntry(const TextEntry &entry);
    void deleteTextEntry(int id);
    void saveTextCategory(int id, const QString &name);
    void deleteTextCategory(int id);
    void getJournalMonth(const QDate &month, QObject &context, std::function<void(JournalMonth)> received);
    void updateJournalPromptAppearance(const JournalPrompt &prompt);
    void saveJournalEntry(const JournalEntry &entry, std::function<void(bool)> finished = {});
    void deleteJournalEntry(int id);
    void saveJournalVariant(int id, const QString &language, const QString &content,
                            std::function<void(bool)> finished);
    void deleteJournalVariant(int id, const QString &language);

    void getLanguageData(QObject &context, std::function<void(std::optional<LanguageData>)> received);
    void getDanceGenres(QObject &context, std::function<void(std::optional<std::vector<DanceGenre>>)> received);
    void getDanceMasteryLevels(QObject &context, std::function<void(std::optional<std::vector<DanceMasteryLevel>>)> received);
    void getDanceCards(int genreId, QObject &context, std::function<void(std::optional<std::vector<DanceCard>>)> received);
    void getDanceThumbnail(int entityId, QObject &context, std::function<void(const QPixmap &)> received);
    void getDanceDetails(int entityId, QObject &context, std::function<void(std::optional<DanceDetails>)> received);
    void updateDance(int entityId, const DanceFields &fields, QObject &context, std::function<void(bool)> finished);
    void getFitnessCatalog(QObject &context, std::function<void(std::optional<FitnessCatalog>)> received);
    void getBodyMeasurements(QObject &context, std::function<void(std::optional<std::vector<BodyMeasurement>>)> received);
    void saveBodyMeasurement(const BodyMeasurement &measurement, QObject &context, LoadFinished finished);
    void deleteBodyMeasurement(int id, QObject &context, LoadFinished finished);
    void getFoods(const QString &query, QObject &context,
                  std::function<void(std::optional<std::vector<FoodSummary>>)> received);
    void getFoodDetails(int foodId, QObject &context,
                        std::function<void(std::optional<FoodDetails>)> received);
    void getRecipes(const QString &query, QObject &context,
                    std::function<void(std::optional<std::vector<RecipeSummary>>)> received);
    void getRecipeDetails(int id, QObject &context,
                          std::function<void(std::optional<RecipeDetails>)> received);
    void saveRecipe(const RecipeSummary &recipe, const std::vector<RecipeIngredient> &ingredients,
                    QObject &context, std::function<void(std::optional<int>)> finished);
    void deleteRecipe(int id, QObject &context, LoadFinished finished);
    void getWorkoutPlans(QObject &context, std::function<void(std::optional<std::vector<WorkoutPlan>>)> received,
                         int excludeExerciseId = 0);
    void getWorkoutPlanExercises(int planId, QObject &context,
                                 std::function<void(std::optional<std::vector<WorkoutPlanExercise>>)> received);
    void createWorkoutPlan(const QString &name);
    void renameWorkoutPlan(int planId, const QString &name);
    void deleteWorkoutPlan(int planId);
    void addWorkoutPlanExercise(int planId, int exerciseId);
    void updateWorkoutPlanExercise(int planId, const WorkoutPlanExercise &exercise, int targetPosition);
    void removeWorkoutPlanExercise(int planId, int exerciseId);
    void getFitnessExercise(int entityId, QObject &context,
                            std::function<void(std::optional<FitnessExerciseDetails>)> received);
    void getMediaAssetBytes(int assetId, QObject &context, std::function<void(QByteArray)> received);
    void saveLanguageContext(int id, const QString &name);
    void deleteLanguageContext(int id);
    void saveMeaning(int id, int contextId, const QString &title);
    void deleteMeaning(int id);
    void saveExpression(const Expression &expression, const QString &newMeaningTitle, int newMeaningContextId,
                        std::function<void(bool)> finished);
    void updateExpressionMeaning(int id, int meaningId);
    void deleteExpression(int id);
    void getExpressionReplacements(QObject &context,
                                   std::function<void(std::optional<std::vector<ExpressionReplacement>>)> received);
    void createExpressionReplacement(const QString &source, const QString &replacement, LoadFinished finished);
    void updateExpressionReplacementStatus(int id, bool isDone, LoadFinished finished);
    void getBooks(QObject &context, std::function<void(QList<Book>)> received);
    void getBook(int id, QObject &context,
                 std::function<void(std::optional<Book>)> received);
    void createBook(qint64 directoryId, const EpubImport &book, std::function<void()> rejected);
    void saveBookMetadata(const Book &book, LoadFinished finished);
    void registerBookCover(int id, LoadFinished finished);
    void recordBookOpened(int id);
    void saveBookBookmark(int id, int chapterIndex, int progressWords, int wordCount, LoadFinished finished);
    void markBookRead(int id, LoadFinished finished);
    void deleteBook(int id, LoadFinished finished);
    void getFileRoots(QObject &context, std::function<void(std::vector<FileRoot>)> received);
    void getFileEntries(const FileLocation &location, QObject &context,
                        std::function<void(std::vector<FileEntry>)> received);
    void createFile(const FileLocation &location, bool directory, QObject &context, LoadFinished finished);
    void renameFile(const FileLocation &location, const QString &name, QObject &context, LoadFinished finished);
    void deleteFile(const FileLocation &location, QObject &context, LoadFinished finished);
    void transferFile(const FileLocation &source, const FileLocation &destination, bool moving,
                      QObject &context, LoadFinished finished);
    void uploadFile(const FileLocation &location, const QString &localFile, QObject &context, LoadFinished finished);
    void getMediaAssets(MediaAssetFilter filter, int albumId, int before, QObject &context,
                        std::function<void(std::optional<MediaAssetPage>)> received,
                        const QString &title = {}, int personId = 0, const QString &beforeAt = {});
    void getArtwork(int id, QObject &context, std::function<void(std::optional<Artwork>)> received);
    void saveArtwork(int id, const Artwork &artwork, const QString &localFile,
                     QObject &context, LoadFinished finished);
    void getMediaAlbums(QObject &context, std::function<void(std::vector<MediaAlbum>)> received);
    void importMediaAsset(const QString &localFile, const MediaAssetImport &metadata,
                          QObject &context, LoadFinished finished);
    void getMediaThumbnail(int id, QObject &context, std::function<void(const QPixmap &)> received);
    void renameMediaIcon(int id, const QString &filename, QObject &context, LoadFinished finished);
    void setMediaAssetTitle(int id, const QString &title, QObject &context, LoadFinished finished);
    static QUrl mediaAssetUrl(int id);
    void downloadMediaAsset(int id, const QString &localFile, LoadFinished finished = {});
    void setMediaAssetFavorite(int id, bool favorite, QObject &context, LoadFinished finished);
    void assignMediaAssets(const QList<int> &ids, int albumId, QObject &context, LoadFinished finished);
    void deleteMediaAssets(const QList<int> &ids, QObject &context, LoadFinished finished);
    void saveMediaAlbum(int id, const QString &name, QObject &context, LoadFinished finished);
    void deleteMediaAlbum(int id, QObject &context, LoadFinished finished);
    void downloadFile(const FileLocation &location, const QString &localFile);
    void getDueFlashcards();
    void getDueFlashcardCount(LoadFinished finished = {});
    void getFlashcardSessions();
    void startFlashcardSession(QObject &context, std::function<void(std::optional<int>)> finished);
    void endFlashcardSession(int sessionId, bool inactive);
    void rateFlashcard(int id, int sessionId, ReviewFlashcard reviewFlashcard);
    void getNodeFlashcards(int nodeId);
    void getAllFlashcards(QObject &context, std::function<void(std::vector<Flashcard>)> received);
    void createFlashcard(std::optional<int> nodeId, const QString& front, const QString& back);
    void updateFlashcardField(std::optional<int> nodeId, int id, FlashcardField field,
                              const QJsonValue& value);
    void deleteFlashcard(std::optional<int> nodeId, int id);
    void getShortTermLearningSets(QObject &context,
        std::function<void(std::optional<std::vector<ShortTermLearningSet>>)> received);
    void createShortTermLearningSet(const QString &title, bool bidirectional,
        QObject &context, std::function<void(bool)> finished);
    void deleteShortTermLearningSet(int id, QObject &context, std::function<void(bool)> finished);
    void resetShortTermLearningSet(int id, QObject &context, std::function<void(bool)> finished);
    void getShortTermLearningCards(int setId, QObject &context,
        std::function<void(std::optional<ShortTermLearningCards>)> received);
    void importShortTermLearningCards(int setId, const QJsonArray &cards,
        QObject &context, std::function<void(bool)> finished);
    void updateShortTermLearningCard(const ShortTermLearningCard &card,
        QObject &context, std::function<void(bool)> finished);
    void deleteShortTermLearningCard(int id, QObject &context, std::function<void(bool)> finished);
    void rateShortTermLearningCard(int id, bool reverse, ShortTermLearningRating rating,
        QObject &context, std::function<void(std::optional<ShortTermLearningProgress>)> received);
    void getNodeSources(int nodeId);
    void linkNodeSource(int nodeId, int sourceId);
    void unlinkNodeSource(int nodeId, int sourceId);
    void getDomainTree(LoadFinished finished = {});
    void updateDomain(int id, const std::optional<QString>& color, const IconAppearance &icon);
    void createDomainNode(int parentId, const QString& name);
    void createRootDomainNode(std::optional<int> domainId, const QString& name);
    void deleteDomainNode(int id);
    void updateDomainNodeField(int id, DomainNodeField field, const QJsonValue& value);
    void updateDomainNodeContext(int nodeId, std::optional<int> contextId, const std::vector<int> &goalIds);
    void updatePursuit(int nodeId, const PursuitGoals &goals);
    void createDocument(int nodeId);
    void getDocument(int nodeId);
    void updateDocument(int nodeId, const QString& content);
    void deleteDocument(int nodeId);
    void getDocumentVersions(int nodeId);
    void restoreDocumentVersion(int nodeId, int version);
    void getEntityFieldVersions(int entityId);
    void getEntityComments(int entityId, QObject &context, std::function<void(std::vector<Comment>)> received);
    QNetworkReply *createComment(int entityId, const QString& content);
    QNetworkReply *updateComment(int id, const QString& content);

    void getProducts(QObject &context, std::function<void(std::optional<std::vector<ProductSummary>>)> finished);
    void getProduct(int id, QObject &context, std::function<void(std::optional<ProductDetails>)> finished);
    void getProductCategories(QObject &context,
                              std::function<void(std::optional<std::vector<ProductCategory>>)> finished);
    void saveProductCategory(int id, int parentId, const QString &name, QObject &context,
                             std::function<void(bool)> finished);
    void deleteProductCategory(int id, QObject &context, std::function<void(int)> finished);
    void saveProduct(const Product &product, QObject &context, std::function<void(int)> finished);
    void saveProductSources(int id, const std::vector<ProductSource> &sourceChanges,
                            const std::vector<int> &removedSources, QObject &context, std::function<void(int)> finished);
    void deleteProduct(int id, QObject &context, std::function<void(int)> finished);
    void setProductImage(int id, const QString &localFile, QObject &context, LoadFinished finished);
    void getShoppingList(QObject &context, std::function<void(std::optional<std::vector<ShoppingListItem>>)> finished);
    void addShoppingListItem(int id, ShoppingListSource source, QObject &context, std::function<void(int)> finished);
    void setShoppingListQuantity(int itemId, int quantity, const QString &unit, QObject &context, LoadFinished finished);
    void getPurchaseDecisions(QObject &context,
                              std::function<void(std::optional<std::vector<PurchaseDecision>>)> finished);
    void savePurchaseDecision(const PurchaseDecision &decision, QObject &context, std::function<void(int)> finished);
    void deletePurchaseDecision(int id, QObject &context, std::function<void(bool)> finished);
    void changePurchaseDecisionProduct(int decisionId, int productId, bool add, QObject &context,
                                      std::function<void(bool)> finished);
    void setPurchaseDecisionProductNote(int decisionId, int productId, const QString &note, QObject &context,
                                       std::function<void(bool)> finished);
    void finishShoppingListItem(int itemId, ShoppingListStatus status, QObject &context,
                                std::function<void(int)> finished);
    void deleteComment(int id);

private:
    static constexpr auto HANDLE_ERROR_LOCALLY = QNetworkRequest::User;
    static constexpr auto SCHEME = "http";
    static constexpr auto HOST = "localhost";
    static constexpr int PORT = 3000;
    static constexpr auto BASE_PATH = "/api";
    static constexpr auto PATH_TASKS = "/tasks";
    static constexpr auto PATH_PERSONS = "/persons";
    static constexpr auto PATH_CONTEXTS = "/contexts";
    static constexpr auto PATH_METADATA = "/metadata";
    static constexpr auto PATH_CALENDAR_ENTRIES = "/calendar-entries";
    static constexpr auto PATH_IDEAS = "/ideas";
    static constexpr auto PATH_MEDIA = "/media";
    static constexpr auto PATH_MUSIC = "/music";
    static constexpr auto PATH_FLASHCARDS = "/flashcards/due";
    static constexpr auto PATH_RSS_FEEDS = "/rss/feeds";
    static constexpr auto PATH_RSS_ENTRIES = "/rss/entries";
    static constexpr auto PATH_SOURCES = "/sources";
    static constexpr auto PATH_SOURCE_CATEGORIES = "/source-categories";
    static constexpr auto PATH_TEXT_ENTRIES = "/text-entries";
    static constexpr auto PATH_TEXT_CATEGORIES = "/text-categories";
    static constexpr auto PATH_JOURNAL = "/journal";
    static constexpr auto PATH_JOURNAL_ENTRIES = "/journal/entries";
    static constexpr auto PATH_LANGUAGE_CONTEXTS = "/language-contexts";
    static constexpr auto PATH_MEANINGS = "/meanings";
    static constexpr auto PATH_EXPRESSIONS = "/expressions";
    static constexpr auto PATH_EXPRESSION_REPLACEMENTS = "/expression-replacements";
    static constexpr auto PATH_BOOKS = "/books";

    static QUrl buildUrl(const QString& path);
    QNetworkReply *getData(const QString &path, const LoadFinished &finished);
    QNetworkReply *getData(const QString &path, bool handleErrorLocally);
    void requestTasks(QObject &context, bool handleErrorLocally,
                      std::function<void(std::optional<std::vector<Task>>)> finished);
    void requestPersons(QObject &context, bool handleErrorLocally,
                        std::function<void(std::optional<std::vector<Person>>)> finished);
    static std::vector<EntityRelation> parseRelations(const QJsonArray &array);
    void sendRelationChange(RelationSource source, const QString &path, const QByteArray &method,
                            const QJsonObject &body, QObject &context, std::function<void(int)> finished);
    void requestDueFlashcards(bool includeFlashcards, LoadFinished finished = {});
    void requestFlashcards(const QString &path, QObject &context,
                           std::function<void(std::vector<Flashcard>)> received);
    void notifyFlashcardsChanged(std::optional<int> nodeId);
    bool requestSucceeded(const QNetworkReply *reply) const;
    bool readJson(QNetworkReply *reply, const QString& operation, QJsonDocument& document);
    void requestPersonalEntry(const QString &path, const QByteArray &method, const QJsonObject &body,
                              QObject &context, DecisionJournalFinished finished);
    void getShoppingData(const QString &path, QObject &context,
                         std::function<void(int, QJsonDocument)> finished);
    void sendShoppingChange(const QString &path, const QByteArray &method, const QJsonObject &body,
                            QObject &context, std::function<void(int, QJsonDocument)> finished);
    void sendChange(const QString &path, const QByteArray &method,
                    const QJsonObject &body, void (ApiClient::*changed)(),
                    std::function<void(bool)> finished = {});
    void changeNodeSource(int nodeId, int sourceId, const QByteArray &method);
    static QUrl fileUrl(const QString &path, const FileLocation &location);
    void sendFileChange(const QUrl &url, const QByteArray &method, const QJsonObject &body,
                        QObject &context, LoadFinished finished);
    void finishFileChange(QNetworkReply *reply, QObject &context, LoadFinished finished);
    void uploadLocalFile(QNetworkRequest request, const QByteArray &method, const QString &localFile,
                         QObject &context, LoadFinished finished);
    void downloadLocalFile(const QUrl &url, const QString &localFile, LoadFinished finished = {});
    void sendNextPlaybackEvent();
    void advancePlaybackEvent();
    void sendShortTermLearningChange(const QString &path, const QByteArray &method,
        const QJsonDocument &body, QObject &context, std::function<void(bool)> finished);
    int getMediaJson(const QString &path, const QString &operation,
                     std::function<bool(int, const QJsonDocument &)> received);
    int patchMediaJson(const QString &path, const QJsonObject &fields,
                       std::function<void(int, bool)> finished);

    QNetworkAccessManager manager;
    struct PendingPlaybackEvent {
        QJsonObject payload;
        int reservedId = 0;
    };
    QQueue<PendingPlaybackEvent> playbackEvents;
    int playbackSessionId = 0;
    int playbackSegmentId = 0;
    Metadata loadedMetadata;
    std::vector<Context> loadedContexts;
    bool metadataLoaded = false;
    bool metadataLoading = false;
    int mediaRequestSequence = 0;
};

#endif //DESKTOP_APICLIENT_H
