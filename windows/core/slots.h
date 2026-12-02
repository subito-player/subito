#pragma once

#include "json.h"
#include "models.h"

#include <QDateTime>
#include <QString>
#include <optional>
#include <utility>
#include <vector>

struct ShowError;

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

    static SlotOverride own(const SlotEntry &entry) { return {Kind::own, entry}; }
    static SlotOverride decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const SlotOverride &other) const { return kind == other.kind && entry == other.entry; }
    bool operator!=(const SlotOverride &other) const { return !(*this == other); }
};

// A concert logo resolved against the concert file (ShowDocument.swift; Picture needs it here).
struct LogoFile
{
    enum class Kind { image, loop };
    Kind kind = Kind::image;
    QString url;

    bool operator==(const LogoFile &other) const { return kind == other.kind && url == other.url; }
};

// The default set saved on this machine, absolute paths; nullopt or an empty path is an empty picture.
struct SlotSet
{
    static const QString fileName;

    qint64 format = currentFormat;
    // Logo 1 and 2.
    std::vector<std::optional<Logo>> logos;
    // Slots 1 to 6; `slots` is a Qt keyword.
    std::vector<std::optional<SlotEntry>> slotEntries;

    static SlotSet decode(const json::Decoder &decoder);
    json::Out encode() const;
    bool operator==(const SlotSet &other) const
    {
        return format == other.format && logos == other.logos && slotEntries == other.slotEntries;
    }

    // Missing is the empty set; a broken file is the empty set plus the reason, and stays on disk untouched.
    static std::pair<SlotSet, std::optional<ShowError>> load(const QString &path);
    // Timestamped in local time, so a later move-aside never replaces an earlier broken file.
    static QString brokenPath(const QString &path, const QDateTime &date);
    // Throws WriteError. overBroken first moves a broken file aside (returned), so no save loses the owner's text.
    std::optional<QString> save(const QString &path, bool overBroken,
                                const QDateTime &now = QDateTime::currentDateTime()) const;
    // The default set has nothing under it, so useDefault and empty both clear the picture.
    void setPicture(int number, const SlotOverride &change);
};

enum class PictureSource { defaultSet, concert };

struct Picture
{
    QString name;
    LogoFile file;
    PictureSource source = PictureSource::defaultSet;

    bool operator==(const Picture &other) const
    {
        return name == other.name && file == other.file && source == other.source;
    }
};

// Where the picture inspector saves the next change.
enum class PictureScope { thisConcert, everyConcert };

// One picture inspector change; a new name or file keeps the other field of the picture shown now.
struct PictureChange
{
    enum class Kind { name, file, empty };
    Kind kind = Kind::empty;
    QString text;
};

// What one inspector change saves; nullopt leaves that side as it is.
struct PictureWrite
{
    std::optional<SlotOverride> defaultSet;
    std::optional<SlotOverride> concert;

    bool operator==(const PictureWrite &other) const
    {
        return defaultSet == other.defaultSet && concert == other.concert;
    }
};

// This concert's own setting for picture n; a logo reads like a slot.
SlotOverride pictureOverride(const Concert &concert, int number);

namespace Pictures {

// nullopt for a name without a file; Every concert also drops this concert's own setting, so the change shows.
std::optional<PictureWrite> write(const PictureChange &change, int number, const std::optional<Picture> &shown,
                                  const std::optional<Concert> &concert, PictureScope scope);
// Back to default has work to do: the concert has its own file, or "" over the default.
bool concertOverrides(int number, const std::optional<Concert> &concert);
// Empty this slot only where the scope has something to clear; Every concert clears this concert too.
bool canEmpty(int number, const std::optional<Picture> &shown, const SlotSet &defaults,
              const std::optional<Concert> &concert, PictureScope scope);
// Always pictureCount entries, nullopt where nothing shows; concert paths resolve against the concert file.
std::vector<std::optional<Picture>> merge(const SlotSet &defaults, const std::optional<Concert> &concert,
                                          const std::optional<QString> &concertURL);
// The same in both languages, so preflight details can carry it.
QString slotName(const std::optional<Picture> &picture, int number);

} // namespace Pictures
