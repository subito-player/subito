#include "slots.h"

#include "paths.h"
#include "showloader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

Logo SlotEntry::logo() const
{
    return {name, file, ShowLoader::playableExtensions.contains(paths::extension(file).toLower())};
}

SlotEntry SlotEntry::decode(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    SlotEntry entry;
    entry.name = container["name"].string();
    entry.file = container["file"].string();
    return entry;
}

json::Out SlotEntry::encode() const
{
    return json::Out::object().set("name", json::Out::of(name)).set("file", json::Out::of(file));
}

SlotOverride SlotOverride::decode(const json::Decoder &decoder)
{
    if (decoder.isNull())
        return {};
    if (decoder.isString()) {
        if (!decoder.string().isEmpty())
            throw json::DecodingError{R"(a slot is null, "" or { "name": ..., "file": ... })", decoder.path()};
        return {Kind::empty};
    }
    return own(SlotEntry::decode(decoder));
}

json::Out SlotOverride::encode() const
{
    switch (kind) {
    case Kind::useDefault:
        return {};
    case Kind::empty:
        return json::Out::of("");
    case Kind::own:
        break;
    }
    return entry.encode();
}

const QString SlotSet::fileName = QStringLiteral("slots.json");

SlotSet SlotSet::decode(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    SlotSet set;
    set.format = container["format"].integer();
    if (const auto list = container.ifPresent("logos")) {
        for (const json::Decoder &logo : list->array())
            set.logos.push_back(logo.isNull() ? std::nullopt : std::optional(Logo::decode(logo)));
    }
    if (const auto list = container.ifPresent("slots")) {
        for (const json::Decoder &slot : list->array())
            set.slotEntries.push_back(slot.isNull() ? std::nullopt : std::optional(SlotEntry::decode(slot)));
    }
    return set;
}

json::Out SlotSet::encode() const
{
    json::Out logoList = json::Out::array();
    for (const auto &logo : logos)
        logoList.items.push_back(logo ? logo->encode() : json::Out());
    json::Out slotList = json::Out::array();
    for (const auto &entry : slotEntries)
        slotList.items.push_back(entry ? entry->encode() : json::Out());
    return json::Out::object().set("format", json::Out::of(format)).set("logos", logoList).set("slots", slotList);
}

std::pair<SlotSet, std::optional<ShowError>> SlotSet::load(const QString &path)
{
    if (!QFileInfo::exists(path))
        return {SlotSet(), std::nullopt};
    try {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            throw ShowError{ShowError::Kind::fileMissing, path};
        return {ShowLoader::decode<SlotSet>(file.readAll(), path), std::nullopt};
    } catch (const ShowError &error) {
        return {SlotSet(), error};
    }
}

QString SlotSet::brokenPath(const QString &path, const QDateTime &date)
{
    const QString stamp = date.toLocalTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    return paths::join(paths::folder(path), paths::stem(path) + ".broken-" + stamp + ".json");
}

std::optional<QString> SlotSet::save(const QString &path, bool overBroken, const QDateTime &now) const
{
    if (!QDir().mkpath(paths::folder(path)))
        throw WriteError{"Cannot create the folder " + QDir::toNativeSeparators(paths::folder(path))};
    std::optional<QString> aside;
    if (overBroken && QFileInfo::exists(path)) {
        const QString target = brokenPath(path, now);
        QFile file(path);
        // rename refuses an existing target, so nothing already set aside is ever replaced.
        if (!file.rename(target))
            throw WriteError{file.errorString()};
        aside = target;
    }
    ShowLoader::write(encode(), path);
    return aside;
}

void SlotSet::setPicture(int number, const SlotOverride &change)
{
    if (number < 1 || number > pictureCount)
        return;
    std::optional<SlotEntry> entry;
    if (change.kind == SlotOverride::Kind::own && !change.entry.file.isEmpty())
        entry = change.entry;
    if (number <= logoCount) {
        if (logos.size() < size_t(number))
            logos.resize(number);
        logos[number - 1] = entry ? std::optional(entry->logo()) : std::nullopt;
    } else {
        const size_t index = number - logoCount - 1;
        if (slotEntries.size() <= index)
            slotEntries.resize(index + 1);
        slotEntries[index] = entry;
    }
    while (!logos.empty() && !logos.back())
        logos.pop_back();
    while (!slotEntries.empty() && !slotEntries.back())
        slotEntries.pop_back();
}

SlotOverride pictureOverride(const Concert &concert, int number)
{
    if (number <= logoCount) {
        if (number < 1 || size_t(number) > concert.logos.size() || !concert.logos[number - 1])
            return {};
        const Logo &logo = *concert.logos[number - 1];
        return logo.path.isEmpty() ? SlotOverride{SlotOverride::Kind::empty}
                                   : SlotOverride::own({logo.name, logo.path});
    }
    const size_t index = number - logoCount - 1;
    return index < concert.slotOverrides.size() ? concert.slotOverrides[index] : SlotOverride();
}

namespace Pictures {

static SlotOverride stored(int number, const std::optional<Concert> &concert)
{
    return concert ? pictureOverride(*concert, number) : SlotOverride();
}

std::optional<PictureWrite> write(const PictureChange &change, int number, const std::optional<Picture> &shown,
                                  const std::optional<Concert> &concert, PictureScope scope)
{
    const SlotOverride current = stored(number, concert);
    SlotOverride written{SlotOverride::Kind::empty};
    switch (change.kind) {
    case PictureChange::Kind::empty:
        break;
    case PictureChange::Kind::name: {
        if (!shown)
            return std::nullopt;
        QString file = shown->file.url;
        // As the concert wrote it, so a relative path outside the show folder stays relative.
        if (scope == PictureScope::thisConcert && shown->source == PictureSource::concert &&
            current.kind == SlotOverride::Kind::own)
            file = current.entry.file;
        written = SlotOverride::own({change.text, file});
        break;
    }
    case PictureChange::Kind::file:
        written = SlotOverride::own({shown ? shown->name : QString(), change.text});
        break;
    }
    if (scope == PictureScope::thisConcert)
        return PictureWrite{std::nullopt, written};
    return PictureWrite{written, current == SlotOverride() ? std::nullopt : std::optional(SlotOverride())};
}

bool concertOverrides(int number, const std::optional<Concert> &concert)
{
    return stored(number, concert) != SlotOverride();
}

bool canEmpty(int number, const std::optional<Picture> &shown, const SlotSet &defaults,
              const std::optional<Concert> &concert, PictureScope scope)
{
    if (scope == PictureScope::thisConcert)
        return shown.has_value();
    const auto pictures = merge(defaults, std::nullopt, std::nullopt);
    const bool fromDefault = number >= 1 && size_t(number) <= pictures.size() && pictures[number - 1];
    return fromDefault || concertOverrides(number, concert);
}

template <typename T> static std::optional<T> entry(const std::vector<std::optional<T>> &list, size_t index)
{
    return index < list.size() ? list[index] : std::nullopt;
}

std::vector<std::optional<Picture>> merge(const SlotSet &defaults, const std::optional<Concert> &concert,
                                          const std::optional<QString> &concertURL)
{
    const auto picture = [&](const std::optional<Logo> &logo, PictureSource source) -> std::optional<Picture> {
        if (!logo || logo->path.isEmpty())
            return std::nullopt;
        const QString url = source == PictureSource::concert && concertURL
                                ? ShowLoader::resolve(logo->path, *concertURL)
                                : paths::internal(logo->path);
        return Picture{logo->name, {logo->loops ? LogoFile::Kind::loop : LogoFile::Kind::image, url}, source};
    };
    std::vector<std::optional<Picture>> pictures;
    for (size_t index = 0; index < size_t(logoCount); ++index) {
        if (concert && index < concert->logos.size() && concert->logos[index])
            pictures.push_back(picture(concert->logos[index], PictureSource::concert));
        else
            pictures.push_back(picture(entry(defaults.logos, index), PictureSource::defaultSet));
    }
    for (size_t index = 0; index < size_t(slotCount); ++index) {
        const SlotOverride change =
            concert && index < concert->slotOverrides.size() ? concert->slotOverrides[index] : SlotOverride();
        switch (change.kind) {
        case SlotOverride::Kind::useDefault: {
            const auto own = entry(defaults.slotEntries, index);
            pictures.push_back(picture(own ? std::optional(own->logo()) : std::nullopt, PictureSource::defaultSet));
            break;
        }
        case SlotOverride::Kind::empty:
            pictures.push_back(std::nullopt);
            break;
        case SlotOverride::Kind::own:
            pictures.push_back(picture(change.entry.logo(), PictureSource::concert));
            break;
        }
    }
    return pictures;
}

QString slotName(const std::optional<Picture> &picture, int number)
{
    const QString name = picture ? picture->name : QString();
    return name.isEmpty() ? "Slot " + QString::number(number - logoCount) : name;
}

} // namespace Pictures
