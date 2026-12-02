#include "conversion.h"

namespace Conversion {

std::optional<QString> candidate(const Finding &finding, const std::vector<Cue> &cues)
{
    if (finding.kind != Finding::Kind::notPlayable || !finding.cueIndex || *finding.cueIndex < 0 ||
        size_t(*finding.cueIndex) >= cues.size() || cues[*finding.cueIndex].kind != Cue::Kind::clip)
        return std::nullopt;
    return cues[*finding.cueIndex].url;
}

QStringList candidates(const std::vector<Cue> &cues, const std::vector<Finding> &findings)
{
    QStringList files;
    for (const Finding &finding : findings) {
        const std::optional<QString> file = candidate(finding, cues);
        if (file && !files.contains(*file))
            files.append(*file);
    }
    return files;
}

} // namespace Conversion
