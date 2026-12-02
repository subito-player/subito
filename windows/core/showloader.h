#pragma once

#include "json.h"
#include "models.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <map>
#include <optional>
#include <utility>
#include <vector>

struct ShowError
{
    enum class Kind {
        fileMissing,
        invalidJSON,
        unsupportedFormat,
        movieContainsMovie,
        concertHasClip,
        movieFileMissing
    };
    Kind kind = Kind::fileMissing;
    // The show; for movieFileMissing the concert that names the movie.
    QString file;
    QString message;
    qint64 format = 0;
    // movieFileMissing: the movie as the concert writes it.
    QString path;

    QString description() const;
    bool operator==(const ShowError &other) const
    {
        return kind == other.kind && file == other.file && message == other.message && format == other.format &&
               path == other.path;
    }
};

// A save that failed: the operating system's reason, or a number JSON cannot hold.
struct WriteError
{
    QString message;
};

struct LoadedConcert
{
    Concert concert;
    QString url;
    // Keyed by the movie item's resolved file.
    std::map<QString, Movie> movies;
};

struct Cue
{
    enum class Kind { clip, black, breakScreen, logo };
    Kind kind = Kind::black;
    Clip clip;
    // The clip's resolved file.
    QString url;
    BreakItem item;
    // 1-based index into Concert.logos.
    qint64 logo = 0;
    // 0-based index among the concert's movies; nullopt for concert-level items.
    std::optional<int> movieIndex;

    bool operator==(const Cue &other) const
    {
        return kind == other.kind && clip == other.clip && url == other.url && item == other.item &&
               logo == other.logo && movieIndex == other.movieIndex;
    }
};

namespace ShowLoader {

inline const QStringList playableExtensions = {"mp4", "mov", "m4v"};
// Listed in a folder import so preflight marks them red and the converter can offer an MP4.
inline const QStringList convertibleExtensions = {"mkv", "webm", "avi", "wmv", "flv",
                                                  "mpg", "mpeg", "ts",  "mts", "m2ts"};

QString resolve(const QString &path, const QString &file);
QString relativePath(const QString &target, const QString &file);

// These throw ShowError.
Movie loadMovie(const QString &path);
LoadedConcert loadConcert(const QString &path);
Movie validate(const Movie &movie, const QString &path);
// Every movie the concert names must exist and load, so this reads those files.
LoadedConcert validate(const Concert &concert, const QString &path);

// These throw WriteError.
void save(const Movie &movie, const QString &path);
void save(const Concert &concert, const QString &path);
// The text plus a newline, atomically, through the stored spelling of an existing file.
void write(const json::Out &value, const QString &path);
QString text(const json::Out &value);
template <typename T> QString text(const T &value)
{
    return text(value.encode());
}

// Numbered clips by number, then name; a convertible one until its MP4 exists. Throws ShowError if unlistable.
Movie movieFromFolder(const QString &folder);
QString movieFile(const QString &folder);
// The folder's movie file, written from its clips the first time; later imports keep the operator's edits.
QString importFolder(const QString &folder);
// A folder becomes its generated movie file, as "Open folder" does.
std::pair<QString, Movie> openMovie(const QString &path);
// "Gala", "Gala.json" and "Gala.concert.json" all name Gala.concert.json; an existing file is never overwritten.
QString createConcert(const QString &path);

std::vector<Cue> flatten(const LoadedConcert &loaded);
std::vector<Cue> flatten(const Movie &movie, const QString &path);
std::vector<Cue> cue(const Item &item, std::optional<int> movieIndex, const QString &base);

// The parsed show after its format check, so a newer format asks for an update even with an unreadable body.
json::Decoder header(const QByteArray &data, const QString &file);
// `file` only names the show in errors.
template <typename T> T decode(const QByteArray &data, const QString &file)
{
    const json::Decoder decoder = header(data, file);
    try {
        return T::decode(decoder);
    } catch (const json::DecodingError &error) {
        throw ShowError{ShowError::Kind::invalidJSON, file, error.description()};
    }
}

} // namespace ShowLoader
