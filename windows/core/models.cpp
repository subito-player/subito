#include "models.h"

#include "paths.h"

#include <QTextBoundaryFinder>
#include <algorithm>
#include <utility>

Logo Logo::decode(const json::Decoder &decoder)
{
    // Unnamed: "path" or {"loop": path}, as before names. Named: the slot form, looping by the file's extension.
    if (decoder.isString())
        return image(decoder.string());
    if (const auto path = decoder.keyed().ifPresent("loop"))
        return loop(path->string());
    return SlotEntry::decode(decoder).logo();
}

json::Out Logo::encode() const
{
    if (!name.isEmpty())
        return SlotEntry{name, path}.encode();
    if (loops)
        return json::Out::object().set("loop", json::Out::of(path));
    return json::Out::of(path);
}

// "NN_name.ext" as (NN, "name"); no digit prefix leaves the whole stem as name.
static std::pair<std::optional<qint64>, QString> filenameParts(const QString &file)
{
    const QString stem = paths::stem(file);
    const qsizetype underscore = stem.indexOf('_');
    const QString prefix = stem.left(std::max<qsizetype>(underscore, 0));
    bool digits = !prefix.isEmpty();
    for (const QChar c : prefix)
        digits = digits && c >= '0' && c <= '9';
    bool fits = false;
    const qint64 number = digits ? prefix.toLongLong(&fits) : 0;
    if (!fits)
        return {std::nullopt, stem};
    return {number, stem.mid(underscore + 1)};
}

std::optional<qint64> Clip::resolvedNumber() const
{
    return number ? number : filenameParts(file).first;
}

QString Clip::resolvedTitle() const
{
    if (title)
        return *title;
    QStringList words;
    for (const QString &word : filenameParts(file).second.split('_', Qt::SkipEmptyParts)) {
        QTextBoundaryFinder graphemes(QTextBoundaryFinder::Grapheme, word);
        const qsizetype first = graphemes.toNextBoundary();
        words.append(word.left(first).toUpper() + word.mid(first));
    }
    return words.join(' ');
}

static std::optional<QString> optionalString(const json::Keyed &container, const QString &key)
{
    const auto value = container.ifPresent(key);
    return value ? std::optional(value->string()) : std::nullopt;
}

static std::optional<double> optionalNumber(const json::Keyed &container, const QString &key)
{
    const auto value = container.ifPresent(key);
    return value ? std::optional(value->number()) : std::nullopt;
}

template <typename T> static void setIfPresent(json::Out &object, const QString &key, const std::optional<T> &value)
{
    if (value)
        object.set(key, json::Out::of(*value));
}

Clip Clip::decode(const json::Keyed &container)
{
    Clip clip;
    clip.file = container["file"].string();
    if (const auto value = container.ifPresent("number"))
        clip.number = value->integer();
    clip.title = optionalString(container, "title");
    clip.plannedEndS = optionalNumber(container, "planned_end_s");
    clip.tailS = optionalNumber(container, "tail_s");
    clip.colour = optionalString(container, "colour");
    clip.brief = optionalString(container, "brief");
    return clip;
}

void Clip::encode(json::Out &object) const
{
    object.set("file", json::Out::of(file));
    setIfPresent(object, "number", number);
    setIfPresent(object, "title", title);
    setIfPresent(object, "planned_end_s", plannedEndS);
    setIfPresent(object, "tail_s", tailS);
    setIfPresent(object, "colour", colour);
    setIfPresent(object, "brief", brief);
}

bool Clip::operator==(const Clip &other) const
{
    return file == other.file && number == other.number && title == other.title && plannedEndS == other.plannedEndS &&
           tailS == other.tailS && colour == other.colour && brief == other.brief;
}

BreakItem BreakItem::decode(const json::Keyed &container)
{
    BreakItem item;
    item.minutes = container["minutes"].number();
    if (const auto value = container.ifPresent("countdown"))
        item.countdown = value->boolean();
    item.text = optionalString(container, "text");
    return item;
}

void BreakItem::encode(json::Out &object) const
{
    object.set("minutes", json::Out::of(minutes)).set("countdown", json::Out::of(countdown));
    setIfPresent(object, "text", text);
}

QString Item::typeName() const
{
    switch (kind) {
    case Kind::clip:
        return QStringLiteral("clip");
    case Kind::black:
        return QStringLiteral("black");
    case Kind::breakScreen:
        return QStringLiteral("break");
    case Kind::logo:
        return QStringLiteral("logo");
    case Kind::movie:
        break;
    }
    return QStringLiteral("movie");
}

Item Item::decode(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    const json::Decoder type = container["type"];
    const QString name = type.string();
    Item item;
    if (name == QLatin1String("clip")) {
        item.kind = Kind::clip;
        item.clip = Clip::decode(container);
    } else if (name == QLatin1String("black")) {
        item.kind = Kind::black;
    } else if (name == QLatin1String("break")) {
        item.kind = Kind::breakScreen;
        item.breakItem = BreakItem::decode(container);
    } else if (name == QLatin1String("logo")) {
        item.kind = Kind::logo;
        item.logo = container["logo"].integer();
    } else if (name == QLatin1String("movie")) {
        item.kind = Kind::movie;
        item.movie = container["file"].string();
    } else {
        throw json::DecodingError{"unknown item type \"" + name + '"', type.path()};
    }
    return item;
}

bool Item::operator==(const Item &other) const
{
    if (kind != other.kind)
        return false;
    switch (kind) {
    case Kind::clip:
        return clip == other.clip;
    case Kind::black:
        return true;
    case Kind::breakScreen:
        return breakItem == other.breakItem;
    case Kind::logo:
        return logo == other.logo;
    case Kind::movie:
        break;
    }
    return movie == other.movie;
}

json::Out Item::encode() const
{
    json::Out object = json::Out::object();
    object.set("type", json::Out::of(typeName()));
    switch (kind) {
    case Kind::clip:
        clip.encode(object);
        break;
    case Kind::black:
        break;
    case Kind::breakScreen:
        breakItem.encode(object);
        break;
    case Kind::logo:
        object.set("logo", json::Out::of(logo));
        break;
    case Kind::movie:
        object.set("file", json::Out::of(movie));
        break;
    }
    return object;
}

static std::vector<Item> decodeItems(const json::Keyed &container)
{
    std::vector<Item> items;
    if (const auto list = container.ifPresent("items")) {
        for (const json::Decoder &item : list->array())
            items.push_back(Item::decode(item));
    }
    return items;
}

static json::Out encodeItems(const std::vector<Item> &items)
{
    json::Out list = json::Out::array();
    for (const Item &item : items)
        list.items.push_back(item.encode());
    return list;
}

Movie Movie::decode(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    Movie movie;
    movie.format = container["format"].integer();
    movie.title = container["title"].string();
    movie.colour = optionalString(container, "colour");
    movie.items = decodeItems(container);
    return movie;
}

json::Out Movie::encode() const
{
    json::Out object = json::Out::object();
    object.set("format", json::Out::of(format)).set("title", json::Out::of(title));
    setIfPresent(object, "colour", colour);
    return object.set("items", encodeItems(items));
}

bool Movie::operator==(const Movie &other) const
{
    return format == other.format && title == other.title && colour == other.colour && items == other.items;
}

Concert Concert::trimmed() const
{
    Concert concert = *this;
    while (!concert.logos.empty() && !concert.logos.back())
        concert.logos.pop_back();
    while (!concert.slotOverrides.empty() && concert.slotOverrides.back().kind == SlotOverride::Kind::useDefault)
        concert.slotOverrides.pop_back();
    return concert;
}

bool Concert::operator==(const Concert &other) const
{
    return format == other.format && title == other.title && logos == other.logos &&
           slotOverrides == other.slotOverrides && items == other.items;
}

Concert Concert::decode(const json::Decoder &decoder)
{
    const json::Keyed container = decoder.keyed();
    Concert concert;
    concert.format = container["format"].integer();
    concert.title = container["title"].string();
    if (const auto list = container.ifPresent("logos")) {
        for (const json::Decoder &logo : list->array())
            concert.logos.push_back(logo.isNull() ? std::nullopt : std::optional(Logo::decode(logo)));
    }
    if (const auto list = container.ifPresent("slots")) {
        for (const json::Decoder &slot : list->array())
            concert.slotOverrides.push_back(SlotOverride::decode(slot));
    }
    concert.items = decodeItems(container);
    return concert;
}

json::Out Concert::encode() const
{
    const Concert concert = trimmed();
    json::Out logoList = json::Out::array();
    for (const auto &logo : concert.logos)
        logoList.items.push_back(logo ? logo->encode() : json::Out());
    json::Out object = json::Out::object();
    object.set("format", json::Out::of(concert.format)).set("title", json::Out::of(concert.title));
    object.set("logos", logoList);
    if (!concert.slotOverrides.empty()) {
        json::Out slotList = json::Out::array();
        for (const SlotOverride &slot : concert.slotOverrides)
            slotList.items.push_back(slot.encode());
        object.set("slots", slotList);
    }
    return object.set("items", encodeItems(concert.items));
}
