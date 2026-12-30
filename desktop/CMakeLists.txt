cmake_minimum_required(VERSION 3.30)
project(desktop VERSION 0.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_AUTOMOC ON)

if (WIN32 AND NOT MINGW)
    message(FATAL_ERROR "The Misa desktop must be built with the MinGW toolchain on Windows.")
endif()

find_package(Qt6 COMPONENTS
        Core
        CorePrivate
        Concurrent
        Gui
        Widgets
        Network
        Multimedia
        REQUIRED)

set(MISA_WINDOWS_ICON assets/icons/app/misa.ico)

if (WIN32)
    set(APP_ICON_RESOURCE desktop.rc)
    set_source_files_properties(desktop.rc PROPERTIES
            COMPILE_DEFINITIONS "MISA_WINDOWS_ICON=\"${CMAKE_CURRENT_SOURCE_DIR}/${MISA_WINDOWS_ICON}\""
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${MISA_WINDOWS_ICON}"
    )
endif()

add_executable(desktop
        main.cpp
        ${APP_ICON_RESOURCE}
        src/api/ApiClient.cpp
        src/api/ApiClientBooks.cpp
        src/api/ApiClientContexts.cpp
        src/api/ApiClientDance.cpp
        src/api/ApiClientFitness.cpp
        src/api/ApiClientFoods.cpp
        src/api/ApiClientFileTransfers.cpp
        src/api/ApiClientMediaAssets.cpp
        src/api/ApiClientIdeas.cpp
        src/api/ApiClientJournal.cpp
        src/api/ApiClientLanguages.cpp
        src/api/ApiClientTextEntries.cpp
        src/api/ApiClientMedia.cpp
        src/api/ApiClientMusic.cpp
        src/api/ApiClientPersons.cpp
        src/api/ApiClientRss.cpp
        src/api/ApiClientShopping.cpp
        src/api/ApiClientShortTermLearning.cpp
        src/api/ApiClientSources.cpp
        src/api/ApiClientTags.cpp
        src/api/ApiClientWork.cpp
        src/api/ApiClient.h
        src/api/ApiJson.h
        src/ImportDirectory.h
        src/books/Epub.cpp
        src/books/Epub.h
        src/ui/Theme.cpp
        src/ui/Theme.h
        src/ui/SoundFeedback.cpp
        src/ui/SoundFeedback.h
        src/ui/AchievementNotifications.cpp
        src/ui/AchievementNotifications.h
        src/ui/AnimationOverlay.cpp
        src/ui/AnimationOverlay.h
        src/ui/ScrollViewer.cpp
        src/ui/ScrollViewer.h
        src/ui/resources/Animations.h
        src/ui/resources/Icons.h
        src/ui/UiLocale.h
        src/ui/ListUi.cpp
        src/ui/ListUi.h
        src/ui/SidebarNavigation.cpp
        src/ui/SidebarNavigation.h
        src/ui/CollapsiblePanel.cpp
        src/ui/CollapsiblePanel.h
        src/ui/ViewTemplate.cpp
        src/ui/ViewTemplate.h
        src/ui/FlowLayout.h
        src/ui/ChipStyle.h
        src/ui/MainWindow.cpp
        src/ui/MainWindow.h
        src/ui/StartupView.cpp
        src/ui/StartupView.h
        src/ui/ChromeBar.cpp
        src/ui/ChromeBar.h
        src/ui/SpeechController.cpp
        src/ui/SpeechController.h
        src/ui/ContextMenuStyle.cpp
        src/ui/ContextMenuStyle.h
        src/ui/EntityContextMenu.cpp
        src/ui/EntityContextMenu.h
        src/ui/NavigationSidebar.cpp
        src/ui/NavigationSidebar.h
        src/ui/NavigationListDelegate.h
        src/ui/WorkspaceManager.cpp
        src/ui/WorkspaceManager.h
        src/ui/WorkspaceSplitter.cpp
        src/ui/WorkspaceSplitter.h
        src/ui/TabGroup.cpp
        src/ui/TabGroup.h
        src/ui/CalendarView.cpp
        src/ui/CalendarView.h
        src/ui/CalendarEntryDialog.cpp
        src/ui/CalendarEntryDialog.h
        src/ui/CalendarEntryLink.cpp
        src/ui/CalendarEntryLink.h
        src/ui/RoutineDialog.cpp
        src/ui/RoutineDialog.h
        src/ui/RoutineView.cpp
        src/ui/RoutineView.h
        src/ui/DateTimePicker.cpp
        src/ui/DateTimePicker.h
        src/ui/NumberPicker.cpp
        src/ui/NumberPicker.h
        src/ui/DialogUtils.cpp
        src/ui/DialogUtils.h
        src/ui/ContentEditor.cpp
        src/ui/ContentEditor.h
        src/ui/TaskEditDialog.cpp
        src/ui/TaskEditDialog.h
        src/ui/TaskLink.cpp
        src/ui/TaskLink.h
        src/ui/EntryLink.cpp
        src/ui/EntryLink.h
        src/ui/ContextLink.cpp
        src/ui/ContextLink.h
        src/ui/IdeaLink.cpp
        src/ui/IdeaLink.h
        src/ui/IdeaEditDialog.cpp
        src/ui/IdeaEditDialog.h
        src/ui/DomainNodeLink.cpp
        src/ui/DomainNodeLink.h
        src/ui/DomainNodeDialogs.h
        src/ui/ExpansionButton.cpp
        src/ui/ExpansionButton.h
        src/ui/GoalSelection.cpp
        src/ui/GoalSelection.h
        src/ui/TaskRelationsDialog.cpp
        src/ui/TaskRelationsDialog.h
        src/ui/RelationLink.cpp
        src/ui/RelationLink.h
        src/ui/TaskRelationRow.cpp
        src/ui/TaskRelationRow.h
        src/ui/VersionHistoryDialog.cpp
        src/ui/VersionHistoryDialog.h
        src/ui/CommentUi.cpp
        src/ui/CommentUi.h
        src/ui/PersonView.cpp
        src/ui/PersonView.h
        src/ui/PersonLink.cpp
        src/ui/PersonLink.h
        src/ui/PersonEditDialog.cpp
        src/ui/PersonEditDialog.h
        src/ui/TaskRatingBadges.cpp
        src/ui/TaskRatingBadges.h
        src/ui/ContextView.cpp
        src/ui/ContextView.h
        src/ui/SettingsView.cpp
        src/ui/SettingsView.h
        src/ui/JournalView.cpp
        src/ui/JournalView.h
        src/ui/LanguageView.cpp
        src/ui/LanguageView.h
        src/ui/RssView.cpp
        src/ui/ShoppingView.cpp
        src/ui/ShoppingView.h
        src/ui/ProductCategoryPaths.cpp
        src/ui/ProductCategoryPaths.h
        src/ui/ProductEditDialog.cpp
        src/ui/ProductEditDialog.h
        src/ui/ProductSourcesDialog.cpp
        src/ui/ProductSourcesDialog.h
        src/models/Product.h
        src/ui/RssView.h
        src/ui/SourceView.cpp
        src/ui/SourceView.h
        src/ui/BookViews.cpp
        src/ui/BookViews.h
        src/ui/CoverCard.h
        src/ui/TextCollectionView.cpp
        src/ui/TextCollectionView.h
        src/ui/GalleryView.cpp
        src/ui/GalleryView.h
        src/ui/DanceView.cpp
        src/ui/DanceView.h
        src/ui/CatalogWidgets.h
        src/ui/FitnessView.cpp
        src/ui/FitnessView.h
        src/ui/BodyProgressView.cpp
        src/ui/BodyProgressView.h
        src/ui/NutritionView.cpp
        src/ui/NutritionView.h
        src/ui/RecipeDialog.cpp
        src/ui/RecipeDialog.h
        src/ui/WorkoutPlanView.cpp
        src/ui/WorkoutPlanView.h
        src/ui/FitnessLabels.h
        src/ui/DanceEditDialog.cpp
        src/ui/DanceEditDialog.h
        src/ui/VideoPlayer.cpp
        src/ui/VideoPlayer.h
        src/ui/VolumePopup.cpp
        src/ui/VolumePopup.h
        src/ui/ArtworkDialog.cpp
        src/ui/ArtworkDialog.h
        src/ui/IconPicker.cpp
        src/ui/IconPicker.h
        src/ui/IconAppearanceEditor.cpp
        src/ui/IconAppearanceEditor.h
        src/ui/MediaView.cpp
        src/ui/MediaView.h
        src/ui/MediaDetailView.cpp
        src/ui/MediaDetailView.h
        src/ui/MediaImages.cpp
        src/ui/MediaImages.h
        src/ui/ImageLightbox.cpp
        src/ui/ImageLightbox.h
        src/ui/MediaSeriesView.cpp
        src/ui/MediaSeriesView.h
        src/ui/MediaUi.h
        src/ui/MediaImportDialog.cpp
        src/ui/MediaImportDialog.h
        src/ui/MusicView.cpp
        src/ui/MusicView.h
        src/ui/GenreChipStyle.h
        src/ui/GenreSelector.cpp
        src/ui/GenreSelector.h
        src/ui/TrackInformationDialog.cpp
        src/ui/TrackInformationDialog.h
        src/ui/TrackResearchUi.h
        src/models/Task.h
        src/models/EntityRelation.h
        src/models/Person.h
        src/models/Context.h
        src/models/IconAppearance.h
        src/models/Goal.h
        src/models/Idea.h
        src/models/Journal.h
        src/models/Language.h
        src/models/Dance.h
        src/models/Fitness.h
        src/models/Food.h
        src/models/Recipe.h
        src/models/Book.h
        src/models/TextEntry.h
        src/models/Media.h
        src/models/MediaAsset.h
        src/models/Track.h
        src/models/Rss.h
        src/models/Source.h
        src/models/Tag.h
        src/models/DomainNode.h
        src/models/Document.h
        src/ui/LearningUi.h
        src/ui/PursuitUi.h
        src/ui/LearningView.cpp
        src/ui/LearningView.h
        src/ui/FlashcardListView.cpp
        src/ui/FlashcardListView.h
        src/ui/ShortTermLearningView.cpp
        src/ui/ShortTermLearningView.h
        src/ui/DomainView.cpp
        src/ui/DomainView.h
        src/ui/EmptyState.cpp
        src/ui/EmptyState.h
        src/ui/DocumentEditor.cpp
        src/ui/DocumentEditor.h
        src/models/Flashcard.h
        src/models/ShortTermLearning.h
        src/models/Metadata.h
        src/models/CalendarEntry.h
        src/models/EntityFieldVersion.h
        src/models/Comment.cpp
        src/models/Comment.h
)
set_target_properties(desktop PROPERTIES
        WIN32_EXECUTABLE "$<CONFIG:Release>"
)
target_link_libraries(desktop
        Qt6::Core
        Qt6::CorePrivate
        Qt6::Concurrent
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::Multimedia
)

file(GLOB MISA_LOCAL_SOUND_FILES CONFIGURE_DEPENDS
        assets/sounds/deck_ui_default_activation.wav
        assets/sounds/deck_ui_hide_modal.wav
        assets/sounds/deck_ui_navigation.wav
        assets/sounds/desktop_toast_default.wav
        assets/sounds/recording_stop.wav
)
if (MISA_LOCAL_SOUND_FILES)
    set(MISA_LOCAL_SOUND_DIRECTORY "$<TARGET_FILE_DIR:desktop>/assets/sounds")
    add_custom_target(desktop_sounds
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${MISA_LOCAL_SOUND_DIRECTORY}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${MISA_LOCAL_SOUND_FILES} "${MISA_LOCAL_SOUND_DIRECTORY}"
            VERBATIM
    )
    add_dependencies(desktop desktop_sounds)
endif()

if (WIN32)
    target_link_libraries(desktop Shell32 Dwmapi)
endif()

if (WIN32)
    get_target_property(QT_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(QT_BIN_DIR "${QT_QMAKE_EXECUTABLE}" DIRECTORY)
    get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(MISA_DESKTOP_DEPLOY_COMMANDS
            COMMAND "${QT_BIN_DIR}/windeployqt.exe" --no-compiler-runtime "$<TARGET_FILE:${PROJECT_NAME}>"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${MINGW_BIN_DIR}/libgcc_s_seh-1.dll"
                    "${MINGW_BIN_DIR}/libstdc++-6.dll"
                    "${MINGW_BIN_DIR}/libwinpthread-1.dll"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    )
    add_custom_command(TARGET desktop POST_BUILD
            ${MISA_DESKTOP_DEPLOY_COMMANDS}
            COMMENT "Deploying Qt and MinGW runtime files"
            VERBATIM
    )
    add_custom_target(deploy_desktop
            ${MISA_DESKTOP_DEPLOY_COMMANDS}
            DEPENDS ${PROJECT_NAME}
            COMMENT "Deploying Qt and MinGW runtime files"
            VERBATIM
    )
endif()

qt_add_resources(desktop "startup_audio"
        PREFIX "/"
        FILES assets/love-death-robots-intro-abschnitt.wav
)

qt_add_resources(desktop "animations"
        PREFIX "/"
        FILES
        assets/Shikinami-Cheerleader-transparent.webp
        assets/Shikinami-Cheerleader-transparent.gif
)

qt_add_resources(desktop "icons"
        PREFIX "/"
        FILES
        assets/icons/app/misa.png
        ${MISA_WINDOWS_ICON}
        assets/icons/navigation/arrow-left.png
        assets/icons/navigation/arrow-right.png
        assets/icons/navigation/chevron-down.png
        assets/icons/navigation/chevron-left.png
        assets/icons/navigation/chevron-right.png
        assets/icons/navigation/close.png
        assets/icons/navigation/expand.png
        assets/icons/navigation/funnel.svg
        assets/icons/navigation/funnel-x.svg
        assets/icons/navigation/hierarchy_arrow_down.png
        assets/icons/navigation/hierarchy_arrow_up.png
        assets/icons/navigation/maximize.png
        assets/icons/navigation/minimize.png
        assets/icons/navigation/panel-left-open.svg
        assets/icons/navigation/panel-left-close.svg
        assets/icons/navigation/panel-right-open.svg
        assets/icons/navigation/panel-right-close.svg
        assets/icons/navigation/sidebar.png
        assets/icons/navigation/split-down.png
        assets/icons/navigation/split-right.png
        assets/icons/features/arrows-up-pursuit.png
        assets/icons/features/arm.png
        assets/icons/features/book.png
        assets/icons/features/box-product.png
        assets/icons/features/bookmark.png
        assets/icons/features/bookmark-selected.png
        assets/icons/features/brain.png
        assets/icons/features/calendar.png
        assets/icons/features/category.png
        assets/icons/features/check.png
        assets/icons/features/checklist.png
        assets/icons/features/clock.png
        assets/icons/features/dancer.png
        assets/icons/features/document-completeness.png
        assets/icons/features/document-verification-completeness.png
        assets/icons/features/document-verification-grade.png
        assets/icons/features/file.png
        assets/icons/features/flag.png
        assets/icons/features/folder.png
        assets/icons/features/goal.png
        assets/icons/features/hashtag.png
        assets/icons/features/inbox-download.png
        assets/icons/features/journal.png
        assets/icons/features/language.png
        assets/icons/features/layers.png
        assets/icons/features/multiple-users-silhouette.png
        assets/icons/features/music-genre-electronic-waveform-path.png
        assets/icons/features/music-genre-hiphop-microphone.png
        assets/icons/features/music-genre-parentless-custom.png
        assets/icons/features/music-genre-pop-sparkler.png
        assets/icons/features/music-genre-rock-guitar.png
        assets/icons/features/film.png
        assets/icons/features/gallery.png
        assets/icons/features/images.png
        assets/icons/features/like.png
        assets/icons/features/love-favorite-heart.png
        assets/icons/features/sound.png
        assets/icons/features/node.png
        assets/icons/features/pause-button.png
        assets/icons/features/person.png
        assets/icons/features/play-button.png
        assets/icons/features/play-next.png
        assets/icons/features/play-previous.png
        assets/icons/features/quill-pen.png
        assets/icons/features/quotes.png
        assets/icons/features/routine.png
        assets/icons/features/rss.png
        assets/icons/features/save.png
        assets/icons/features/search.png
        assets/icons/features/setting.png
        assets/icons/features/shopping-cart.png
        assets/icons/features/shopping-list.png
        assets/icons/features/shuffle.png
        assets/icons/features/star.png
        assets/icons/features/sprout.png
        assets/icons/features/thoughts.png
        assets/icons/features/volume.png
        assets/icons/actions/add.png
        assets/icons/actions/blocked.png
        assets/icons/actions/check.png
        assets/icons/actions/copy.png
        assets/icons/actions/delete.png
        assets/icons/actions/download.png
        assets/icons/actions/edit.png
        assets/icons/actions/link.png
        assets/icons/actions/mic.png
        assets/icons/actions/octagon.svg
        assets/icons/actions/open.png
        assets/icons/actions/option.png
        assets/icons/actions/send.png
        assets/icons/actions/speech-bubble.png
        assets/icons/actions/stop-button.png
        assets/icons/actions/version_history.png
)
