#pragma once

#include <QMetaType>
#include <optional>

// Note: copies of the CueCore types in ShowState.swift until W3 switches to the core port.
enum class Slot { A, B };

struct Cover
{
    enum Kind { Black, Logo };
    Kind kind = Black;
    // Logo: 1 and 2 are the logos, 3 to 8 the slots.
    int number = 0;

    static Cover black() { return {Black, 0}; }
    static Cover logo(int number) { return {Logo, number}; }
    bool operator==(const Cover &other) const { return kind == other.kind && number == other.number; }
    bool operator!=(const Cover &other) const { return !(*this == other); }
};

struct Base
{
    enum Kind { Black, Logo, Break, Clip };
    Kind kind = Black;
    int number = 0;
    Slot slot = Slot::A;

    static Base black() { return {Black, 0, Slot::A}; }
    static Base logo(int number) { return {Logo, number, Slot::A}; }
    static Base breakScreen() { return {Break, 0, Slot::A}; }
    static Base clip(Slot slot) { return {Clip, 0, slot}; }
    bool operator==(const Base &other) const
    {
        return kind == other.kind && (kind != Logo || number == other.number) && (kind != Clip || slot == other.slot);
    }
    bool operator!=(const Base &other) const { return !(*this == other); }
};

constexpr double logoFade = 0.5;
constexpr int logoCount = 2;
constexpr int pictureCount = 8;

// ShowState.fadesCover: only a logo coming over the picture or leaving it fades; GO, black and logo swaps cut.
inline bool fadesCover(const std::optional<Cover> &from, const std::optional<Cover> &to, bool withGo)
{
    if (withGo)
        return false;
    const bool fromLogo = from && from->kind == Cover::Logo;
    const bool toLogo = to && to->kind == Cover::Logo;
    return (!from && toLogo) || (fromLogo && !to);
}

inline const char *slotName(Slot slot)
{
    return slot == Slot::A ? "A" : "B";
}

Q_DECLARE_METATYPE(Slot)
