#ifndef DESKTOP_TRACKRESEARCHUI_H
#define DESKTOP_TRACKRESEARCHUI_H

#include "../models/Track.h"

#include <array>

struct TrackResearchTaskOption {
    const char *label;
    bool TrackResearchTasks::*enabled;
};

inline constexpr std::array trackResearchTaskOptions{
    TrackResearchTaskOption{"Ähnliche Songs finden", &TrackResearchTasks::findSimilarTracks},
    TrackResearchTaskOption{"Originalversion finden", &TrackResearchTasks::findOriginalVersion},
    TrackResearchTaskOption{"YouTube-Kanal durchforsten", &TrackResearchTasks::exploreYouTubeChannel},
};

#endif // DESKTOP_TRACKRESEARCHUI_H
