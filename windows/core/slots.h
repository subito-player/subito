#pragma once

#include "json.h"

#include <QString>

// Note: only the parts of Slots.swift that Models needs; the rest comes with its vectors (W2c).

struct Logo;

// Pictures 1 and 2 are Logo 1 and 2, pictures 3 to 8 are slots 1 to 6; a cover shows picture n as logo n.
constexpr int pictureCount = 8;
constexpr int logoCount = 2;
constexpr int slotCount = pictureCount - logoCount;

struct SlotEntry
{
    QString name;
    QString file;

    // A video file loops muted; anything else shows as an image.
    Logo logo() const;

    static SlotEntry decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const SlotEntry &other) const { return name == other.name && file == other.file; }
};

// A concert's change to one slot of the default set.
struct SlotOverride
{
    enum class Kind { useDefault, empty, own };
    Kind kind = Kind::useDefault;
    SlotEntry entry;

    static SlotOverride decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const SlotOverride &other) const { return kind == other.kind && entry == other.entry; }
};
