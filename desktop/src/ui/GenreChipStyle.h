#ifndef DESKTOP_GENRECHIPSTYLE_H
#define DESKTOP_GENRECHIPSTYLE_H

#include "resources/Icons.h"

#include <QStringView>

#include <array>

namespace GenreChipStyle {
struct Group {
    const char *name;
    const char *accent;
    Icons::Resource icon;
};

inline constexpr std::array groups{
    Group{"Classical", "#C9AD78", Icons::GenreClassical},
    Group{"Electronic", "#60A5C8", Icons::GenreElectronic},
    Group{"Hip Hop", "#D49460", Icons::GenreHipHop},
    Group{"Pop", "#C982AA", Icons::GenrePop},
    Group{"Rock", "#C47070", Icons::GenreRock},
    Group{"Eigenständige Genres", "#80B89A", Icons::GenreStandalone},
};
inline constexpr int standaloneGroup = static_cast<int>(groups.size()) - 1;

inline int groupForParent(const QStringView name) {
    for (int index = 0; index < standaloneGroup; ++index) {
        if (name == QLatin1StringView(groups[index].name)) {
            return index;
        }
    }
    return standaloneGroup;
}

inline int tint(const int index) {
    return index == standaloneGroup ? 37 : 27;
}

inline QIcon icon(const int index) {
    static const auto icons = [] {
        std::array<QIcon, groups.size()> result;
        for (size_t group = 0; group < groups.size(); ++group) {
            result[group] = Icons::get(groups[group].icon, QColor(groups[group].accent));
        }
        return result;
    }();
    return icons[index];
}
}

#endif // DESKTOP_GENRECHIPSTYLE_H
