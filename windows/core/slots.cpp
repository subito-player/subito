#include "slots.h"

#include "models.h"
#include "paths.h"
#include "showloader.h"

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
    return {Kind::own, SlotEntry::decode(decoder)};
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
