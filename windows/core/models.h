#pragma once

#include "json.h"

#include <QString>
#include <optional>
#include <vector>

constexpr qint64 currentFormat = 1;

struct SlotOverride;

struct Logo
{
    QString name;
    // Empty for a logo number with no file.
    QString path;
    bool loops = false;

    static Logo image(const QString &path, const QString &name = {}) { return {name, path, false}; }
    static Logo loop(const QString &path, const QString &name = {}) { return {name, path, true}; }

    static Logo decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const Logo &other) const
    {
        return name == other.name && path == other.path && loops == other.loops;
    }
};

struct Clip
{
    QString file;
    std::optional<qint64> number;
    std::optional<QString> title;
    std::optional<double> plannedEndS;
    std::optional<double> tailS;
    std::optional<QString> colour;
    std::optional<QString> brief;

    std::optional<qint64> resolvedNumber() const;
    QString resolvedTitle() const;

    static Clip decode(const json::Keyed &container);
    void encode(json::Out &object) const;
    bool operator==(const Clip &other) const;
};

struct BreakItem
{
    double minutes = 0;
    bool countdown = false;
    std::optional<QString> text;

    static BreakItem decode(const json::Keyed &container);
    void encode(json::Out &object) const;
    bool operator==(const BreakItem &other) const
    {
        return minutes == other.minutes && countdown == other.countdown && text == other.text;
    }
};

struct Item
{
    enum class Kind { clip, black, breakScreen, logo, movie };
    Kind kind = Kind::black;
    Clip clip;
    BreakItem breakItem;
    // 1-based index into Concert.logos.
    qint64 logo = 0;
    // The movie file as the concert writes it.
    QString movie;

    QString typeName() const;

    static Item decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const Item &other) const;
};

struct Movie
{
    qint64 format = currentFormat;
    QString title;
    std::optional<QString> colour;
    std::vector<Item> items;

    static Movie decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const Movie &other) const;
};

struct Concert
{
    qint64 format = currentFormat;
    QString title;
    // Logo 1 and 2 over the default set: nullopt = the default, an empty path = none in this concert.
    std::vector<std::optional<Logo>> logos;
    // Slots 1 to 6 over the default set; `slots` is a Qt keyword.
    std::vector<SlotOverride> slotOverrides;
    std::vector<Item> items;

    // Trailing "use the default" entries say nothing.
    Concert trimmed() const;

    static Concert decode(const json::Decoder &decoder);
    // No `slots` key unless one is overridden, so an older file saves back unchanged.
    json::Out encode() const;
    bool operator==(const Concert &other) const;
};

// Concert's slot overrides and the default set both need Logo, so Slots.swift's part comes after it.
#include "slots.h"
