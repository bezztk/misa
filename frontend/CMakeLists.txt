cmake_minimum_required(VERSION 3.30)
project(frontend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_AUTOMOC ON)

if (WIN32 AND NOT MSVC)
    message(FATAL_ERROR "The Misa frontend must be built with the MSVC toolchain.")
endif()

find_package(Qt6 COMPONENTS
        Core
        CorePrivate
        Concurrent
        Gui
        Widgets
        Network
        REQUIRED)

if (WIN32)
    set(APP_ICON_RESOURCE frontend.rc)
endif()

add_executable(frontend
        main.cpp
        ${APP_ICON_RESOURCE}
        src/api/ApiClient.cpp
        src/api/ApiClientBooks.cpp
        src/api/ApiClientContexts.cpp
        src/api/ApiClientFiles.cpp
        src/api/ApiClientIdeas.cpp
        src/api/ApiClientLiterary.cpp
        src/api/ApiClientMedia.cpp
        src/api/ApiClientRss.cpp
        src/api/ApiClientShortTermLearning.cpp
        src/api/ApiClientSources.cpp
        src/api/ApiClientWork.cpp
        src/api/ApiClient.h
        src/api/ApiJson.h
        src/books/Epub.cpp
        src/books/Epub.h
        src/ui/Theme.cpp
        src/ui/Theme.h
        src/ui/UiLocale.h
        src/ui/ListUi.cpp
        src/ui/ListUi.h
        src/ui/MainWindow.cpp
        src/ui/MainWindow.h
        src/ui/ContextMenuStyle.cpp
        src/ui/ContextMenuStyle.h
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
        src/ui/TaskEditDialog.cpp
        src/ui/TaskEditDialog.h
        src/ui/VersionHistoryDialog.cpp
        src/ui/VersionHistoryDialog.h
        src/ui/CommentUi.cpp
        src/ui/CommentUi.h
        src/ui/TaskView.cpp
        src/ui/TaskView.h
        src/ui/TaskPriority.h
        src/ui/ContextView.cpp
        src/ui/ContextView.h
        src/ui/IdeaView.cpp
        src/ui/IdeaView.h
        src/ui/RssView.cpp
        src/ui/RssView.h
        src/ui/SourceView.cpp
        src/ui/SourceView.h
        src/ui/BookViews.cpp
        src/ui/BookViews.h
        src/ui/LiteraryView.cpp
        src/ui/LiteraryView.h
        src/ui/FileView.cpp
        src/ui/FileView.h
        src/ui/MediaView.cpp
        src/ui/MediaView.h
        src/ui/MediaDetailView.cpp
        src/ui/MediaDetailView.h
        src/ui/MediaImages.cpp
        src/ui/MediaImages.h
        src/ui/MediaSeriesView.cpp
        src/ui/MediaSeriesView.h
        src/ui/MediaUi.h
        src/ui/MediaImportDialog.cpp
        src/ui/MediaImportDialog.h
        src/models/Task.h
        src/models/Context.h
        src/models/Idea.h
        src/models/Book.h
        src/models/LiteraryEntry.h
        src/models/Media.h
        src/models/Rss.h
        src/models/Source.h
        src/models/FileEntry.h
        src/models/DomainNode.h
        src/models/Document.h
        src/ui/LearningUi.h
        src/ui/PursuitUi.h
        src/ui/LearningView.cpp
        src/ui/LearningView.h
        src/ui/ShortTermLearningView.cpp
        src/ui/ShortTermLearningView.h
        src/ui/DomainView.cpp
        src/ui/DomainView.h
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
set_target_properties(frontend PROPERTIES
        WIN32_EXECUTABLE "$<CONFIG:Release>"
)
target_link_libraries(frontend
        Qt6::Core
        Qt6::CorePrivate
        Qt6::Concurrent
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
)

if (WIN32)
    target_link_libraries(frontend Shell32 Dwmapi)
endif()

target_compile_options(frontend PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

if (WIN32)
    get_target_property(QT_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(QT_BIN_DIR "${QT_QMAKE_EXECUTABLE}" DIRECTORY)
    add_custom_target(deploy_frontend
            COMMAND "${QT_BIN_DIR}/windeployqt.exe" "$<TARGET_FILE:${PROJECT_NAME}>"
            DEPENDS ${PROJECT_NAME}
            COMMENT "Deploying Qt runtime files"
            VERBATIM
    )
endif()

qt_add_resources(frontend "icons"
        PREFIX "/"
        FILES
        assets/icons/arrows-up-pursuit.png
        assets/icons/calendar.png
        assets/icons/category.png
        assets/icons/option.png
        assets/icons/file.png
        assets/icons/rss.png
        assets/icons/open.png
        assets/icons/copy.png
        assets/icons/clock.png
        assets/icons/infinity.png
        assets/icons/add.png
        assets/icons/edit.png
        assets/icons/delete.png
        assets/icons/misa.png
        assets/icons/node.png
        assets/icons/version_history.png
        assets/icons/speech-bubble.png
        assets/icons/quill-pen.png
        assets/icons/quotes.png
        assets/icons/thoughts.png
        assets/icons/bookmark.png
        assets/icons/movie-clapper.png
        assets/icons/layers.png
        assets/icons/checklist.png
        assets/icons/folder.png
        assets/icons/book.png
        assets/icons/sidebar.png
        assets/icons/left-arrow.png
        assets/icons/right-arrow.png
        assets/icons/routine.png
        assets/icons/close.png
        assets/icons/split-right.png
        assets/icons/split-down.png
)
