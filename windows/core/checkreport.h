#pragma once

#include "preflight.h"

#include <QString>
#include <optional>
#include <vector>

// The `--check` result: one JSON object for scripts, English only.
struct CheckReport
{
    // The values are the exit codes; error: the show itself could not be loaded.
    enum class Result { ok = 0, warnings = 1, blocked = 2, error = 3 };

    struct Entry
    {
        QString severity;
        // 0-based index into the flattened cue list; nullopt for show-level findings.
        std::optional<int> cue;
        std::optional<QString> number;
        // The cue's title, or the show's for a show-level finding.
        QString title;
        QString kind;
        QString detail;
    };

    QString show;
    QString title;
    int cueCount = 0;
    std::vector<Entry> findings;
    Result result = Result::ok;
    std::optional<QString> error;

    // Findings of severity ok are not reported; a show without cues is never ok.
    CheckReport(const QString &show, const QString &title, const std::vector<Cue> &cues,
                const std::vector<Finding> &findings);
    static CheckReport failed(const QString &show, const QString &error);

    int exitCode() const;
    QString resultName() const;
    // Sorted keys, slashes intact, one trailing newline; every entry has every key, null where empty.
    QString json() const;

private:
    CheckReport() = default;
};
