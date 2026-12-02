#include "recovery.h"

#include "json.h"
#include "paths.h"
#include "showloader.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>

namespace Recovery {

static LaunchPlan recover(const RecoveryState &state, const QString &path)
{
    if (state.recoveries >= maxRecoveries)
        return {LaunchPlan::Kind::skipRecovery, path, state.mode};
    return {LaunchPlan::Kind::recover, path, state.mode, state.liveIndex, state.livePosition.value_or(0)};
}

LaunchPlan plan(const std::optional<RecoveryState> &state, const std::optional<QString> &launchArgument)
{
    if (launchArgument) {
        if (!state || state->cleanExit || !state->showPath || !paths::same(*state->showPath, *launchArgument))
            return {LaunchPlan::Kind::open, *launchArgument};
        return recover(*state, *launchArgument);
    }
    if (!state || !state->showPath)
        return {};
    return state->cleanExit ? LaunchPlan{LaunchPlan::Kind::open, *state->showPath} : recover(*state, *state->showPath);
}

qint64 recoveries(const LaunchPlan &plan, const std::optional<RecoveryState> &state)
{
    switch (plan.kind) {
    case LaunchPlan::Kind::recover:
        return (state ? state->recoveries : 0) + 1;
    case LaunchPlan::Kind::skipRecovery:
        return state ? state->recoveries : 0;
    case LaunchPlan::Kind::open:
    case LaunchPlan::Kind::empty:
        break;
    }
    return 0;
}

// Swift's synthesized enum coding: { "black": {} } or { "logo": { "_0": 2 } }.
static Cover decodeCover(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    QStringList known;
    for (const QString &key : container.keys()) {
        if (key == QLatin1String("black") || key == QLatin1String("logo"))
            known.append(key);
    }
    if (known.size() != 1)
        throw json::DecodingError{"Invalid number of keys found, expected one.", decoder.path()};
    if (known.first() == QLatin1String("black")) {
        container["black"].keyed();
        return Cover::black();
    }
    return Cover::logo(container["logo"].keyed()["_0"].integer());
}

static json::Out encodeCover(const Cover &cover)
{
    if (cover.kind == Cover::Kind::black)
        return json::Out::object().set("black", json::Out::object());
    return json::Out::object().set("logo", json::Out::object().set("_0", json::Out::of(cover.number)));
}

// Foundation's .iso8601: internet date and time; a fraction, a lowercase z and an offset without colon pass too.
static QDateTime date(const QString &text)
{
    static const QRegularExpression format(
        QStringLiteral(R"(^(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?)(?:[Zz]|([+-]\d{2}):?(\d{2}))$)"));
    const QRegularExpressionMatch match = format.match(text);
    const QString zone = match.captured(2).isEmpty() ? "Z" : match.captured(2) + ':' + match.captured(3);
    const QDateTime value =
        match.hasMatch() ? QDateTime::fromString(match.captured(1) + zone, Qt::ISODateWithMs) : QDateTime();
    if (!value.isValid())
        throw json::DecodingError{"Expected date string to be ISO8601-formatted."};
    return value;
}

std::optional<RecoveryState> load(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    try {
        const json::Keyed container = json::Decoder::parse(file.readAll()).keyed();
        RecoveryState state;
        if (const auto value = container.ifPresent("showPath"))
            state.showPath = value->string();
        const auto mode = modeNamed(container["mode"].string());
        if (!mode)
            return std::nullopt;
        state.mode = *mode;
        if (const auto value = container.ifPresent("liveIndex"))
            state.liveIndex = value->integer();
        if (const auto value = container.ifPresent("livePosition"))
            state.livePosition = value->number();
        if (const auto value = container.ifPresent("cover"))
            state.cover = decodeCover(*value);
        state.cleanExit = container["cleanExit"].boolean();
        state.recoveries = container["recoveries"].integer();
        state.savedAt = date(container["savedAt"].string());
        return state;
    } catch (const json::DecodingError &) {
        return std::nullopt;
    }
}

void save(const RecoveryState &state, const QString &path)
{
    json::Out object = json::Out::object();
    if (state.showPath)
        object.set("showPath", json::Out::of(*state.showPath));
    object.set("mode", json::Out::of(modeName(state.mode)));
    if (state.liveIndex)
        object.set("liveIndex", json::Out::of(*state.liveIndex));
    if (state.livePosition)
        object.set("livePosition", json::Out::of(*state.livePosition));
    if (state.cover)
        object.set("cover", encodeCover(*state.cover));
    object.set("cleanExit", json::Out::of(state.cleanExit));
    object.set("recoveries", json::Out::of(state.recoveries));
    object.set("savedAt", json::Out::of(state.savedAt.toUTC().toString(Qt::ISODate)));
    QByteArray data;
    try {
        data = (json::write(object) + '\n').toUtf8();
    } catch (const json::EncodingError &error) {
        throw WriteError{error.message};
    }
    if (!QDir().mkpath(paths::folder(path)))
        throw WriteError{"Cannot create the folder " + QDir::toNativeSeparators(paths::folder(path))};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        throw WriteError{file.errorString()};
}

} // namespace Recovery
