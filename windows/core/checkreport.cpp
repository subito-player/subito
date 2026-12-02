#include "checkreport.h"

#include <algorithm>
#include <iterator>

static std::pair<std::optional<QString>, QString> describe(const Cue &cue)
{
    switch (cue.kind) {
    case Cue::Kind::clip: {
        const std::optional<qint64> number = cue.clip.resolvedNumber();
        return {number ? std::optional(QString::asprintf("%02lld", static_cast<long long>(*number))) : std::nullopt,
                cue.clip.resolvedTitle()};
    }
    case Cue::Kind::black:
        return {std::nullopt, QStringLiteral("Black")};
    case Cue::Kind::breakScreen:
        return {std::nullopt, cue.item.text.value_or(QStringLiteral("Break"))};
    case Cue::Kind::logo:
        break;
    }
    return {std::nullopt, "Logo " + QString::number(cue.logo)};
}

CheckReport::CheckReport(const QString &show, const QString &title, const std::vector<Cue> &cues,
                         const std::vector<Finding> &findings)
    : show(show), title(title), cueCount(int(cues.size()))
{
    std::vector<Finding> reported;
    if (cues.empty())
        reported.push_back({Severity::warn, std::nullopt, Finding::Kind::emptyShow, {}});
    std::copy_if(findings.begin(), findings.end(), std::back_inserter(reported),
                 [](const Finding &finding) { return finding.severity != Severity::ok; });
    for (const Finding &finding : reported) {
        const bool known = finding.cueIndex && *finding.cueIndex >= 0 && size_t(*finding.cueIndex) < cues.size();
        const auto [number, cueTitle] =
            known ? describe(cues[*finding.cueIndex]) : std::pair<std::optional<QString>, QString>{std::nullopt, title};
        this->findings.push_back({severityName(finding.severity), known ? finding.cueIndex : std::nullopt, number,
                                  cueTitle, Finding::kindName(finding.kind), finding.detail});
    }
    const auto blocks = [](const Finding &finding) { return finding.severity == Severity::block; };
    result = std::any_of(reported.begin(), reported.end(), blocks) ? Result::blocked
             : reported.empty()                                    ? Result::ok
                                                                   : Result::warnings;
}

CheckReport CheckReport::failed(const QString &show, const QString &error)
{
    CheckReport report;
    report.show = show;
    report.result = Result::error;
    report.error = error;
    return report;
}

int CheckReport::exitCode() const
{
    return int(result);
}

QString CheckReport::resultName() const
{
    switch (result) {
    case Result::ok:
        return QStringLiteral("ok");
    case Result::warnings:
        return QStringLiteral("warnings");
    case Result::blocked:
        return QStringLiteral("blocked");
    case Result::error:
        break;
    }
    return QStringLiteral("error");
}

QString CheckReport::json() const
{
    const auto orNull = [](const auto &value, auto make) { return value ? make(*value) : json::Out(); };
    std::vector<json::Out> entries;
    for (const Entry &entry : findings) {
        json::Out object = json::Out::object();
        object.set("severity", json::Out::of(entry.severity));
        object.set("cue", orNull(entry.cue, [](int cue) { return json::Out::of(qint64(cue)); }));
        object.set("number", orNull(entry.number, [](const QString &number) { return json::Out::of(number); }));
        object.set("title", json::Out::of(entry.title));
        object.set("kind", json::Out::of(entry.kind));
        object.set("detail", json::Out::of(entry.detail));
        entries.push_back(object);
    }
    json::Out object = json::Out::object();
    object.set("show", json::Out::of(show));
    object.set("title", json::Out::of(title));
    object.set("cues", json::Out::of(qint64(cueCount)));
    object.set("findings", json::Out::array(entries));
    object.set("result", json::Out::of(resultName()));
    // Left out when nil, unlike the entries' null fields.
    if (error)
        object.set("error", json::Out::of(*error));
    return json::write(object) + '\n';
}
