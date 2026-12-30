#pragma once

#include "../Theme.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>

namespace Icons {
    enum class Appearance { MainTheme, Destructive, Original, Hierarchy, Dependency, PreferredOrder, Related };

    struct Resource {
        const char *path{};
        Appearance appearance = Appearance::MainTheme;
    };

    inline constexpr Resource Misa{.path = ":/assets/icons/app/misa.png"};
    inline constexpr Resource MisaWindows{.path = ":/assets/icons/app/misa.ico"};

    inline constexpr Resource ArrowLeft{.path = ":/assets/icons/navigation/arrow-left.png"};
    inline constexpr Resource ArrowRight{.path = ":/assets/icons/navigation/arrow-right.png"};
    inline constexpr Resource ChevronDown{.path = ":/assets/icons/navigation/chevron-down.png"};
    inline constexpr Resource ChevronLeft{.path = ":/assets/icons/navigation/chevron-left.png"};
    inline constexpr Resource ChevronRight{.path = ":/assets/icons/navigation/chevron-right.png"};
    inline constexpr Resource Close{.path = ":/assets/icons/navigation/close.png"};
    inline constexpr Resource Expand{.path = ":/assets/icons/navigation/expand.png"};
    inline constexpr Resource Funnel{.path = ":/assets/icons/navigation/funnel.svg"};
    inline constexpr Resource FunnelX{.path = ":/assets/icons/navigation/funnel-x.svg"};
    inline constexpr Resource HierarchyDown{.path = ":/assets/icons/navigation/hierarchy_arrow_down.png"};
    inline constexpr Resource HierarchyUp{.path = ":/assets/icons/navigation/hierarchy_arrow_up.png"};
    inline constexpr Resource Maximize{.path = ":/assets/icons/navigation/maximize.png"};
    inline constexpr Resource Minimize{.path = ":/assets/icons/navigation/minimize.png"};
    inline constexpr Resource PanelLeftOpen{.path = ":/assets/icons/navigation/panel-left-open.svg"};
    inline constexpr Resource PanelLeftClose{.path = ":/assets/icons/navigation/panel-left-close.svg"};
    inline constexpr Resource PanelRightOpen{.path = ":/assets/icons/navigation/panel-right-open.svg"};
    inline constexpr Resource PanelRightClose{.path = ":/assets/icons/navigation/panel-right-close.svg"};
    inline constexpr Resource Sidebar{.path = ":/assets/icons/navigation/sidebar.png"};
    inline constexpr Resource SplitDown{.path = ":/assets/icons/navigation/split-down.png"};
    inline constexpr Resource SplitRight{.path = ":/assets/icons/navigation/split-right.png"};

    inline constexpr Resource Pursuit{.path = ":/assets/icons/features/arrows-up-pursuit.png"};
    inline constexpr Resource Book{.path = ":/assets/icons/features/book.png"};
    inline constexpr Resource BoxProduct{.path = ":/assets/icons/features/box-product.png"};
    inline constexpr Resource Bookmark{.path = ":/assets/icons/features/bookmark.png"};
    inline constexpr Resource BookmarkSelected{
        .path = ":/assets/icons/features/bookmark-selected.png",
        .appearance = Appearance::Original
    };
    inline constexpr Resource Brain{.path = ":/assets/icons/features/brain.png"};
    inline constexpr Resource Calendar{.path = ":/assets/icons/features/calendar.png"};
    inline constexpr Resource Category{.path = ":/assets/icons/features/category.png"};
    inline constexpr Resource Check{.path = ":/assets/icons/features/check.png"};
    inline constexpr Resource Checklist{.path = ":/assets/icons/features/checklist.png"};
    inline constexpr Resource Clock{.path = ":/assets/icons/features/clock.png"};
    inline constexpr Resource DocumentCompleteness{.path = ":/assets/icons/features/document-completeness.png"};
    inline constexpr Resource DocumentVerificationCompleteness{
        .path = ":/assets/icons/features/document-verification-completeness.png"
    };
    inline constexpr Resource DocumentVerificationGrade{.path = ":/assets/icons/features/document-verification-grade.png"};
    inline constexpr Resource File{.path = ":/assets/icons/features/file.png"};
    inline constexpr Resource Flag{.path = ":/assets/icons/features/flag.png"};
    inline constexpr Resource Folder{.path = ":/assets/icons/features/folder.png"};
    inline constexpr Resource Gallery{.path = ":/assets/icons/features/gallery.png"};
    inline constexpr Resource Dance{.path = ":/assets/icons/features/dancer.png"};
    inline constexpr Resource Fitness{.path = ":/assets/icons/features/arm.png"};
    inline constexpr Resource Images{.path = ":/assets/icons/features/images.png"};
    inline constexpr Resource Favorite{.path = ":/assets/icons/features/love-favorite-heart.png"};
    inline constexpr Resource Like{.path = ":/assets/icons/features/like.png", .appearance = Appearance::Original};
    inline constexpr Resource Goal{.path = ":/assets/icons/features/goal.png"};
    inline constexpr Resource Hashtag{.path = ":/assets/icons/features/hashtag.png"};
    inline constexpr Resource Inbox{.path = ":/assets/icons/features/inbox-download.png"};
    inline constexpr Resource Journal{.path = ":/assets/icons/features/journal.png"};
    inline constexpr Resource Language{.path = ":/assets/icons/features/language.png"};
    inline constexpr Resource Layers{.path = ":/assets/icons/features/layers.png"};
    inline constexpr Resource Media{.path = ":/assets/icons/features/film.png"};
    inline constexpr Resource Music{.path = ":/assets/icons/features/sound.png"};
    inline constexpr Resource GenreElectronic{.path = ":/assets/icons/features/music-genre-electronic-waveform-path.png"};
    inline constexpr Resource Microphone{.path = ":/assets/icons/features/music-genre-hiphop-microphone.png"};
    inline constexpr Resource GenreHipHop = Microphone;
    inline constexpr Resource GenrePop{.path = ":/assets/icons/features/music-genre-pop-sparkler.png"};
    inline constexpr Resource GenreRock{.path = ":/assets/icons/features/music-genre-rock-guitar.png"};
    inline constexpr Resource GenreStandalone{.path = ":/assets/icons/features/music-genre-parentless-custom.png"};
    inline constexpr Resource Person{.path = ":/assets/icons/features/person.png"};
    inline constexpr Resource Persons{.path = ":/assets/icons/features/multiple-users-silhouette.png"};
    inline constexpr Resource Node{.path = ":/assets/icons/features/node.png"};
    inline constexpr Resource Pause{.path = ":/assets/icons/features/pause-button.png"};
    inline constexpr Resource Play{.path = ":/assets/icons/features/play-button.png"};
    inline constexpr Resource PlayNext{.path = ":/assets/icons/features/play-next.png"};
    inline constexpr Resource PlayPrevious{.path = ":/assets/icons/features/play-previous.png"};
    inline constexpr Resource QuillPen{.path = ":/assets/icons/features/quill-pen.png"};
    inline constexpr Resource Quotes{.path = ":/assets/icons/features/quotes.png"};
    inline constexpr Resource Routine{.path = ":/assets/icons/features/routine.png"};
    inline constexpr Resource Rss{.path = ":/assets/icons/features/rss.png"};
    inline constexpr Resource Save{.path = ":/assets/icons/features/save.png"};
    inline constexpr Resource Search{.path = ":/assets/icons/features/search.png"};
    inline constexpr Resource Settings{.path = ":/assets/icons/features/setting.png"};
    inline constexpr Resource ShoppingCart{.path = ":/assets/icons/features/shopping-cart.png"};
    inline constexpr Resource ShoppingList{.path = ":/assets/icons/features/shopping-list.png"};
    inline constexpr Resource Shuffle{.path = ":/assets/icons/features/shuffle.png"};
    inline constexpr Resource Star{.path = ":/assets/icons/features/star.png"};
    inline constexpr Resource Sprout{.path = ":/assets/icons/features/sprout.png"};
    inline constexpr Resource Thoughts{.path = ":/assets/icons/features/thoughts.png"};
    inline constexpr Resource Volume{.path = ":/assets/icons/features/volume.png"};

    inline constexpr Resource Add{.path = ":/assets/icons/actions/add.png"};
    inline constexpr Resource Blocked{.path = ":/assets/icons/actions/blocked.png"};
    inline constexpr Resource CheckAction{.path = ":/assets/icons/actions/check.png"};
    inline constexpr Resource Copy{.path = ":/assets/icons/actions/copy.png"};
    inline constexpr Resource Delete{.path = ":/assets/icons/actions/delete.png", .appearance = Appearance::Destructive};
    inline constexpr Resource Download{.path = ":/assets/icons/actions/download.png"};
    inline constexpr Resource Edit{.path = ":/assets/icons/actions/edit.png"};
    inline constexpr Resource Link{.path = ":/assets/icons/actions/link.png"};
    inline constexpr Resource Dictate{.path = ":/assets/icons/actions/mic.png"};
    inline constexpr Resource Open{.path = ":/assets/icons/actions/open.png"};
    inline constexpr Resource Octagon{.path = ":/assets/icons/actions/octagon.svg"};
    inline constexpr Resource Options{.path = ":/assets/icons/actions/option.png"};
    inline constexpr Resource Send{.path = ":/assets/icons/actions/send.png"};
    inline constexpr Resource Comments{.path = ":/assets/icons/actions/speech-bubble.png"};
    inline constexpr Resource StopRecording{.path = ":/assets/icons/actions/stop-button.png", .appearance = Appearance::Destructive};
    inline constexpr Resource VersionHistory{.path = ":/assets/icons/actions/version_history.png"};

    inline QIcon tinted(QPixmap pixmap, const QColor &color) {
        if (pixmap.isNull()) return {};
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), color);
        painter.end();
        return QIcon(pixmap);
    }

    inline QIcon get(const Resource &resource, const QColor &color) {
        return tinted(QPixmap(resource.path), color);
    }

    inline QColor appearanceColor(const Appearance appearance) {
        switch (appearance) {
            case Appearance::Destructive: return Theme::color("destructiveIcon");
            case Appearance::Hierarchy: return Theme::color("info");
            case Appearance::Dependency: return Theme::color("destructiveIcon");
            case Appearance::PreferredOrder: return Theme::color("relationPreferredOrder");
            case Appearance::Related: return Theme::color("textSecondary");
            default: return Theme::color("iconDefault");
        }
    }

    inline QIcon get(const Resource &resource) {
        if (resource.appearance == Appearance::Original) {
            return QIcon(resource.path);
        }
        return get(resource, appearanceColor(resource.appearance));
    }
}
