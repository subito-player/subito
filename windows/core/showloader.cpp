#include "showloader.h"

#include "paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>

QString ShowError::description() const
{
    const QString name = paths::fileName(file);
    switch (kind) {
    case Kind::fileMissing:
        return "Cannot read " + QDir::toNativeSeparators(file) + ": the file is missing or unreadable.";
    case Kind::invalidJSON:
        return name + " is not valid: " + message;
    case Kind::unsupportedFormat:
        return QStringLiteral("%1 uses format %2, but this version only reads format %3. Update the app.")
            .arg(name)
            .arg(format)
            .arg(currentFormat);
    case Kind::movieContainsMovie:
        return name + " is a movie but contains another movie. Movies cannot be nested.";
    case Kind::concertHasClip:
        return name + " is a concert but contains a clip. Put clips in a movie and add the movie.";
    case Kind::movieFileMissing:
        break;
    }
    return name + " refers to the movie " + path + ", which does not exist.";
}

namespace ShowLoader {

QString resolve(const QString &path, const QString &file)
{
    return paths::resolve(path, file);
}

QString relativePath(const QString &target, const QString &file)
{
    return paths::relative(target, file);
}

json::Decoder header(const QByteArray &data, const QString &file)
{
    try {
        json::Decoder decoder = json::Decoder::parse(data);
        const qint64 format = decoder.keyed()["format"].integer();
        if (format > currentFormat)
            throw ShowError{ShowError::Kind::unsupportedFormat, file, {}, format};
        return decoder;
    } catch (const json::DecodingError &error) {
        throw ShowError{ShowError::Kind::invalidJSON, file, error.description()};
    }
}

template <typename T> static T read(const QString &path)
{
    QFile file(paths::existing(path));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly))
        throw ShowError{ShowError::Kind::fileMissing, path};
    return decode<T>(file.readAll(), path);
}

Movie loadMovie(const QString &path)
{
    return validate(read<Movie>(path), path);
}

LoadedConcert loadConcert(const QString &path)
{
    return validate(read<Concert>(path), path);
}

Movie validate(const Movie &movie, const QString &path)
{
    for (const Item &item : movie.items) {
        if (item.kind == Item::Kind::movie)
            throw ShowError{ShowError::Kind::movieContainsMovie, path};
    }
    return movie;
}

LoadedConcert validate(const Concert &concert, const QString &path)
{
    LoadedConcert loaded{concert, path, {}};
    for (const Item &item : concert.items) {
        if (item.kind == Item::Kind::clip)
            throw ShowError{ShowError::Kind::concertHasClip, path};
        if (item.kind != Item::Kind::movie)
            continue;
        const QString movie = resolve(item.movie, path);
        if (paths::existing(movie).isEmpty())
            throw ShowError{ShowError::Kind::movieFileMissing, path, {}, 0, item.movie};
        loaded.movies[movie] = loadMovie(movie);
    }
    return loaded;
}

QString text(const json::Out &value)
{
    try {
        // Windows matches names exactly and has them NFC; a Mac edit may hand in NFD.
        return json::write(value).normalized(QString::NormalizationForm_C);
    } catch (const json::EncodingError &error) {
        throw WriteError{error.message};
    }
}

void write(const json::Out &value, const QString &path)
{
    const QByteArray data = (text(value) + '\n').toUtf8();
    // Through the stored name, so a show found by its NFD spelling is replaced, never given an NFC twin.
    const QString stored = paths::existing(path);
    QSaveFile file(stored.isEmpty() ? path : stored);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        throw WriteError{file.errorString()};
}

void save(const Movie &movie, const QString &path)
{
    write(movie.encode(), path);
}

void save(const Concert &concert, const QString &path)
{
    write(concert.encode(), path);
}

// Swift's String order: canonical equivalence, then code points.
static bool before(const QString &a, const QString &b)
{
    return a.normalized(QString::NormalizationForm_C).toUcs4() < b.normalized(QString::NormalizationForm_C).toUcs4();
}

Movie movieFromFolder(const QString &folder)
{
    const QString found = paths::existing(folder);
    if (found.isEmpty() || !QFileInfo(found).isDir())
        throw ShowError{ShowError::Kind::fileMissing, folder};
    const QStringList names =
        QDir(found).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    // Listed so preflight marks them red and the converter can offer an MP4.
    static const QStringList convertibleExtensions = {"mkv", "webm", "avi", "wmv", "flv",
                                                      "mpg", "mpeg", "ts",  "mts", "m2ts"};
    const auto kind = [](const QString &name) { return paths::extension(name).toLower(); };
    const auto stem = [](const QString &name) { return paths::stem(name).normalized(QString::NormalizationForm_C); };
    // A converted copy takes its source's place.
    QStringList playable;
    for (const QString &name : names) {
        if (playableExtensions.contains(kind(name)))
            playable.append(stem(name));
    }
    std::vector<std::pair<qint64, QString>> entries;
    for (const QString &name : names) {
        const bool listed = playableExtensions.contains(kind(name)) ||
                            (convertibleExtensions.contains(kind(name)) && !playable.contains(stem(name)));
        const auto number = Clip{name}.resolvedNumber();
        if (listed && number)
            entries.emplace_back(*number, name);
    }
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
        return a.first != b.first ? a.first < b.first : before(a.second, b.second);
    });
    Movie movie;
    movie.title = paths::fileName(folder);
    for (const auto &entry : entries)
        movie.items.push_back({Item::Kind::clip, Clip{entry.second}});
    return movie;
}

QString movieFile(const QString &folder)
{
    return paths::join(paths::internal(folder), paths::fileName(folder) + ".movie.json");
}

QString importFolder(const QString &folder)
{
    const QString path = movieFile(folder);
    if (!paths::existing(path).isEmpty())
        return path;
    save(movieFromFolder(folder), path);
    return path;
}

std::pair<QString, Movie> openMovie(const QString &path)
{
    const QString found = paths::existing(path);
    const QString file = !found.isEmpty() && QFileInfo(found).isDir() ? importFolder(path) : path;
    return {file, loadMovie(file)};
}

QString createConcert(const QString &path)
{
    QString name = paths::fileName(path);
    for (const QLatin1String suffix : {QLatin1String(".json"), QLatin1String(".concert")}) {
        if (name.endsWith(suffix))
            name.chop(suffix.size());
    }
    const QString file = paths::join(paths::folder(path), name + ".concert.json");
    if (paths::existing(file).isEmpty()) {
        Concert concert;
        concert.title = name;
        save(concert, file);
    }
    return file;
}

std::vector<Cue> cue(const Item &item, std::optional<int> movieIndex, const QString &base)
{
    Cue cue;
    cue.movieIndex = movieIndex;
    switch (item.kind) {
    case Item::Kind::clip:
        cue.kind = Cue::Kind::clip;
        cue.clip = item.clip;
        cue.url = resolve(item.clip.file, base);
        break;
    case Item::Kind::black:
        cue.kind = Cue::Kind::black;
        break;
    case Item::Kind::breakScreen:
        cue.kind = Cue::Kind::breakScreen;
        cue.item = item.breakItem;
        break;
    case Item::Kind::logo:
        cue.kind = Cue::Kind::logo;
        cue.logo = item.logo;
        break;
    case Item::Kind::movie:
        return {};
    }
    return {cue};
}

static void expand(std::vector<Cue> &cues, const Movie &movie, const QString &path, int movieIndex)
{
    for (const Item &item : movie.items) {
        for (const Cue &entry : cue(item, movieIndex, path))
            cues.push_back(entry);
    }
}

std::vector<Cue> flatten(const LoadedConcert &loaded)
{
    std::vector<Cue> cues;
    int movieIndex = 0;
    for (const Item &item : loaded.concert.items) {
        if (item.kind != Item::Kind::movie) {
            for (const Cue &entry : cue(item, std::nullopt, loaded.url))
                cues.push_back(entry);
            continue;
        }
        const QString path = resolve(item.movie, loaded.url);
        const auto movie = loaded.movies.find(path);
        if (movie != loaded.movies.end())
            expand(cues, movie->second, path, movieIndex);
        ++movieIndex;
    }
    return cues;
}

std::vector<Cue> flatten(const Movie &movie, const QString &path)
{
    std::vector<Cue> cues;
    expand(cues, movie, path, 0);
    return cues;
}

} // namespace ShowLoader
