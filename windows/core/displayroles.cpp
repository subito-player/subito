#include "displayroles.h"

#include <algorithm>

DisplayRoles::DisplayRoles(const std::vector<DisplayInfo> &displays, quint32 main, std::optional<quint32> preferred)
{
    const auto groupOf = [&](quint32 id) {
        const auto found = std::find_if(displays.begin(), displays.end(), [&](const auto &d) { return d.id == id; });
        return found == displays.end() ? id : found->mirrorOf;
    };
    const auto builtIn = std::find_if(displays.begin(), displays.end(), [](const auto &d) { return d.builtIn; });
    control = builtIn == displays.end() ? main : builtIn->id;
    if (builtIn == displays.end() && preferred && groupOf(*preferred) == groupOf(main) &&
        std::any_of(displays.begin(), displays.end(), [&](const auto &d) { return d.id == *preferred && d.active; })) {
        const auto other = std::find_if(displays.begin(), displays.end(),
                                        [&](const auto &d) { return d.active && d.mirrorOf != groupOf(main); });
        if (other != displays.end())
            control = other->id;
    }
    const quint32 group = groupOf(control);
    for (const DisplayInfo &display : displays) {
        if (display.active && display.id != control && display.mirrorOf != group)
            candidates.push_back(display.id);
    }
    if (preferred && std::count(candidates.begin(), candidates.end(), *preferred))
        output = preferred;
    else if (!candidates.empty())
        output = candidates.front();
    const auto mirrored = std::find_if(displays.begin(), displays.end(),
                                       [&](const auto &d) { return d.id != control && d.mirrorOf == group; });
    if (mirrored != displays.end())
        mirror = mirrored->id;
}
