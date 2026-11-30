#pragma once

#include "../Theme.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>

namespace Icons {

enum class Appearance { Original, Tab, Control, Destructive, FlashcardSession };

struct Resource {
    const char *path;
    Appearance appearance = Appearance::Original;
};

inline constexpr Resource Misa{":/assets/icons/app/misa.png"};
inline constexpr Resource MisaWindows{":/assets/icons/app/misa.ico"};

inline constexpr Resource Close{":/assets/icons/navigation/close.png"};
inline constexpr Resource LeftArrow{":/assets/icons/navigation/left-arrow.png", Appearance::Control};
inline constexpr Resource RightArrow{":/assets/icons/navigation/right-arrow.png", Appearance::Control};
inline constexpr Resource Sidebar{":/assets/icons/navigation/sidebar.png", Appearance::Control};
inline constexpr Resource SplitDown{":/assets/icons/navigation/split-down.png"};
inline constexpr Resource SplitRight{":/assets/icons/navigation/split-right.png"};

inline constexpr Resource Pursuit{":/assets/icons/features/arrows-up-pursuit.png"};
inline constexpr Resource Book{":/assets/icons/features/book.png"};
inline constexpr Resource Bookmark{":/assets/icons/features/bookmark.png"};
inline constexpr Resource Calendar{":/assets/icons/features/calendar.png"};
inline constexpr Resource Category{":/assets/icons/features/category.png"};
inline constexpr Resource Checklist{":/assets/icons/features/checklist.png"};
inline constexpr Resource Clock{":/assets/icons/features/clock.png"};
inline constexpr Resource File{":/assets/icons/features/file.png"};
inline constexpr Resource Folder{":/assets/icons/features/folder.png"};
inline constexpr Resource Layers{":/assets/icons/features/layers.png"};
inline constexpr Resource Media{":/assets/icons/features/movie-clapper.png"};
inline constexpr Resource Node{":/assets/icons/features/node.png"};
inline constexpr Resource QuillPen{":/assets/icons/features/quill-pen.png"};
inline constexpr Resource Quotes{":/assets/icons/features/quotes.png"};
inline constexpr Resource Routine{":/assets/icons/features/routine.png"};
inline constexpr Resource Rss{":/assets/icons/features/rss.png"};
inline constexpr Resource Thoughts{":/assets/icons/features/thoughts.png"};

inline constexpr Resource Add{":/assets/icons/actions/add.png"};
inline constexpr Resource Copy{":/assets/icons/actions/copy.png"};
inline constexpr Resource Delete{":/assets/icons/actions/delete.png", Appearance::Destructive};
inline constexpr Resource Edit{":/assets/icons/actions/edit.png"};
inline constexpr Resource Open{":/assets/icons/actions/open.png"};
inline constexpr Resource Options{":/assets/icons/actions/option.png"};
inline constexpr Resource Comments{":/assets/icons/actions/speech-bubble.png"};
inline constexpr Resource VersionHistory{":/assets/icons/actions/version_history.png"};

inline constexpr Resource BookTab{Book.path, Appearance::Tab};
inline constexpr Resource BookmarkTab{Bookmark.path, Appearance::Tab};
inline constexpr Resource CalendarTab{Calendar.path, Appearance::Tab};
inline constexpr Resource CategoryTab{Category.path, Appearance::Tab};
inline constexpr Resource ChecklistTab{Checklist.path, Appearance::Tab};
inline constexpr Resource FolderTab{Folder.path, Appearance::Tab};
inline constexpr Resource LayersTab{Layers.path, Appearance::Tab};
inline constexpr Resource MediaTab{Media.path, Appearance::Tab};
inline constexpr Resource QuillPenTab{QuillPen.path, Appearance::Tab};
inline constexpr Resource QuotesTab{Quotes.path, Appearance::Tab};
inline constexpr Resource RoutineTab{Routine.path, Appearance::Tab};
inline constexpr Resource RssTab{Rss.path, Appearance::Tab};
inline constexpr Resource ThoughtsTab{Thoughts.path, Appearance::Tab};
inline constexpr Resource FlashcardSession{Layers.path, Appearance::FlashcardSession};

inline QPixmap tintedPixmap(QPixmap pixmap, const QColor &color) {
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();
    return pixmap;
}

inline QIcon get(const Resource &resource) {
    if (resource.appearance == Appearance::Destructive) {
        return QIcon(tintedPixmap(QPixmap(resource.path), Theme::color("destructiveIcon")));
    }
    if (resource.appearance == Appearance::FlashcardSession) {
        return QIcon(tintedPixmap(QPixmap(resource.path), Theme::color("flashcardSessionAccent")));
    }

    const QIcon source(resource.path);
    if (resource.appearance == Appearance::Tab || resource.appearance == Appearance::Control) {
        const QPixmap pixmap = source.pixmap(Theme::iconSize("tabIconSourceSize"));
        QIcon icon(tintedPixmap(pixmap, Theme::color("textSecondary")));
        if (resource.appearance == Appearance::Control) {
            const QPixmap active = tintedPixmap(pixmap, Theme::color("textPrimary"));
            icon.addPixmap(active, QIcon::Active);
            icon.addPixmap(active, QIcon::Normal, QIcon::On);
            icon.addPixmap(tintedPixmap(pixmap, Theme::color("borderControl")), QIcon::Disabled);
        }
        return icon;
    }
    return source;
}

}
