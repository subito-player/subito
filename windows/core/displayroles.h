#pragma once

#include <QtGlobal>
#include <optional>
#include <vector>

// Ids are the platform's display ids; the core stays QtCore only.
struct DisplayInfo
{
    quint32 id = 0;
    // The mirror set's primary display, or the display itself when it is not mirrored.
    quint32 mirrorOf = 0;
    bool builtIn = false;
    bool active = true;

    static DisplayInfo make(quint32 id, std::optional<quint32> mirrorOf = std::nullopt, bool builtIn = false,
                            bool active = true)
    {
        return {id, mirrorOf.value_or(id), builtIn, active};
    }
};

struct DisplayRoles
{
    quint32 control = 0;
    // Displays that may be the output, in the platform's order.
    std::vector<quint32> candidates;
    std::optional<quint32> output;
    // Shows the control screen, so it is never an output.
    std::optional<quint32> mirror;

    // Control: lid-open panel, else main unless main is the active saved pick; output never shows control.
    DisplayRoles(const std::vector<DisplayInfo> &displays, quint32 main, std::optional<quint32> preferred);
    bool operator==(const DisplayRoles &other) const
    {
        return control == other.control && candidates == other.candidates && output == other.output &&
               mirror == other.mirror;
    }
};
