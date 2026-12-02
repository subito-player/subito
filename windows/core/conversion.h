#pragma once

#include "preflight.h"

#include <QString>
#include <QStringList>
#include <optional>
#include <vector>

// The converter itself stays on the Mac (windows-plan.md, Deferred); only its pick of clips is shared.
namespace Conversion {

// The clip of a blocked "cannot play" finding: the file is there, the player just cannot open it.
std::optional<QString> candidate(const Finding &finding, const std::vector<Cue> &cues);
// Once each, in show order.
QStringList candidates(const std::vector<Cue> &cues, const std::vector<Finding> &findings);

} // namespace Conversion
