#include "mcpserver.h"
#include "paths.h"
#include "showdocument.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

struct ToolError
{
    QString message;
};

// The client's working folder is unknown, so a relative path could name any file.
QString fileURL(const std::optional<QJsonValue> &value)
{
    const QString path = value ? value->toString() : QString();
    if (path.isEmpty())
        throw ToolError{QStringLiteral("path is required: an absolute path or one starting with ~.")};
    const QString expanded = paths::expandHome(path);
    if (!paths::isAbsolute(expanded))
        throw ToolError{path + " is relative: give an absolute path or one starting with ~."};
    return paths::clean(expanded);
}

// A missing file keeps its cleaned spelling; an existing one has its symlinks resolved.
QString canonical(const QString &path)
{
    const QString clean = paths::clean(path);
    const QString real = QFileInfo(clean).canonicalFilePath();
    return real.isEmpty() ? clean : real;
}

// The app reads ~ as a folder name, so it is expanded; inside the file's folder tree becomes relative.
QString stored(const QString &path, const QString &file)
{
    const QString expanded = path.startsWith('~') ? paths::expandHome(path) : path;
    if (!paths::isAbsolute(expanded))
        return path;
    const QString relative = paths::relative(expanded, file);
    return paths::isAbsolute(relative) ? expanded : relative;
}

Movie storingRelative(Movie movie, const QString &file)
{
    for (Item &item : movie.items) {
        if (item.kind == Item::Kind::clip)
            item.clip.file = stored(item.clip.file, file);
    }
    return movie;
}

Concert storingRelative(Concert concert, const QString &file)
{
    for (Item &item : concert.items) {
        if (item.kind == Item::Kind::movie)
            item.movie = stored(item.movie, file);
    }
    for (std::optional<Logo> &logo : concert.logos) {
        if (logo)
            logo->path = stored(logo->path, file);
    }
    for (SlotOverride &slot : concert.slotOverrides) {
        if (slot.kind == SlotOverride::Kind::own)
            slot.entry.file = stored(slot.entry.file, file);
    }
    return concert;
}

QString read(const QString &path)
{
    const ShowDocument document = ShowDocument::loadReadOnly(path);
    json::Out result = json::Out::object();
    result.set("path", json::Out::of(document.url()));
    result.set("saved", json::Out::of(!paths::existing(document.url()).isEmpty()));
    result.set("show",
               document.concert() ? document.concert()->encode() : document.movies().at(document.url()).encode());
    return ShowLoader::text(result);
}

} // namespace

QStringList MCPServer::showFiles(const std::optional<QString> &showPath)
{
    if (!showPath)
        return {};
    QString file = paths::clean(*showPath);
    if (QFileInfo(paths::existing(file)).isDir())
        file = ShowLoader::movieFile(file);
    QFile handle(paths::existing(file));
    if (!paths::fileName(file).endsWith(QLatin1String(".concert.json")) || handle.fileName().isEmpty() ||
        !handle.open(QIODevice::ReadOnly))
        return {file};
    QStringList files = {file};
    try {
        for (const Item &item : ShowLoader::decode<Concert>(handle.readAll(), file).items) {
            if (item.kind == Item::Kind::movie)
                files.append(ShowLoader::resolve(item.movie, file));
        }
    } catch (const ShowError &) {
        return {file};
    }
    return files;
}

std::optional<std::pair<QString, bool>> MCPServer::call(const QString &tool, const std::optional<QJsonValue> &raw) const
{
    QString path = QStringLiteral("-");
    QString text;
    QString outcome;
    // The error text when the tool fails.
    std::optional<QString> failed;
    try {
        if (raw && !raw->isObject())
            throw ToolError{QStringLiteral("arguments must be a JSON object.")};
        const QJsonObject arguments = raw ? raw->toObject() : QJsonObject();
        const auto argument = [&](const char *key) {
            return arguments.contains(QLatin1String(key)) ? std::optional(arguments.value(QLatin1String(key)))
                                                          : std::nullopt;
        };
        if (tool == QLatin1String("show_file_format")) {
            const std::optional<QString> format = showFileFormat ? showFileFormat() : std::nullopt;
            if (!format)
                throw ToolError{
                    QStringLiteral("show-files.md is missing from the app bundle: rebuild the app with make app.")};
            text = *format;
            outcome = QStringLiteral("ok");
        } else if (tool == QLatin1String("read_show")) {
            path = fileURL(argument("path"));
            text = read(path);
            outcome = QStringLiteral("ok");
        } else if (tool == QLatin1String("write_show")) {
            path = fileURL(argument("path"));
            std::optional<QString> trashed;
            try {
                if (!check)
                    throw ToolError{QStringLiteral("this server cannot check shows.")};
                trashed = write(arguments.value(QLatin1String("show")), path);
            } catch (const ToolError &error) {
                throw ToolError{"Not written: " + error.message};
            } catch (const ShowError &error) {
                throw ToolError{"Not written: " + error.description()};
            } catch (const WriteError &error) {
                throw ToolError{"Not written: " + error.message};
            } catch (const std::exception &error) {
                throw ToolError{"Not written: " + QString::fromLocal8Bit(error.what())};
            }
            // The file is on disk now, so a failing check must not read as "not written".
            const CheckReport report = [&] {
                try {
                    return check(path);
                } catch (const std::exception &error) {
                    throw ToolError{"Written, but checking it failed: " + QString::fromLocal8Bit(error.what())};
                }
            }();
            const QString note = trashed ? "The previous " + paths::fileName(path) + " is in the Trash as " +
                                               paths::fileName(*trashed) + ".\n"
                                         : QString();
            text = note + report.json();
            outcome = QStringLiteral("written") + (trashed ? QStringLiteral(", previous in the Trash") : QString()) +
                      ", check " + report.resultName();
        } else if (tool == QLatin1String("check_show")) {
            path = fileURL(argument("path"));
            if (!check)
                throw ToolError{QStringLiteral("this server cannot check shows.")};
            const CheckReport report = check(path);
            text = report.json();
            outcome = "check " + report.resultName();
        } else {
            return std::nullopt;
        }
    } catch (const ToolError &error) {
        failed = error.message;
    } catch (const ShowError &error) {
        failed = error.description();
    } catch (const WriteError &error) {
        failed = error.message;
    } catch (const std::exception &error) {
        // A hook that throws costs one answer, never the server.
        failed = QString::fromLocal8Bit(error.what());
    }
    if (failed)
        text = *failed;
    try {
        if (log)
            log("mcp " + tool + ' ' + path + ": " + (failed ? "error: " + text : outcome));
    } catch (const std::exception &) {
        // A log that fails never costs the answer.
    }
    return std::pair(text, bool(failed));
}

// Checked with the loader's own rules before anything touches the disk, so an invalid show is never written.
std::optional<QString> MCPServer::write(const QJsonValue &value, const QString &path) const
{
    const QString name = paths::fileName(path);
    const bool isConcert = name.endsWith(QLatin1String(".concert.json"));
    if (!isConcert && !name.endsWith(QLatin1String(".movie.json")))
        throw ToolError{name + " is not a show file name: it must end in .movie.json or .concert.json."};
    const QString folder = paths::folder(path);
    if (!QFileInfo(paths::existing(folder)).isDir())
        throw ToolError{"the folder " + folder + " does not exist."};
    if (!value.isObject())
        throw ToolError{QStringLiteral("show must be the complete movie or concert as a JSON object.")};
    const QByteArray data = QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact);
    // An atomic save replaces a symlink with a plain file, so the write goes to the file it points at.
    const QString onDisk = paths::existing(path);
    // A new file is named NFC, as Windows keeps a name as written and macOS sends it decomposed.
    const QString destination =
        canonical(onDisk.isEmpty() ? paths::join(paths::existing(folder), name.normalized(QString::NormalizationForm_C))
                                   : onDisk);
    // The stored paths are validated, so a ~ or absolute movie ref is checked as the app will read it.
    std::function<void()> save;
    if (isConcert) {
        const Concert concert = storingRelative(ShowLoader::decode<Concert>(data, path), path);
        ShowLoader::validate(concert, path);
        save = [concert, destination] { ShowLoader::save(concert, destination); };
    } else {
        const Movie movie = storingRelative(ShowLoader::decode<Movie>(data, path), path);
        ShowLoader::validate(movie, path);
        save = [movie, destination] { ShowLoader::save(movie, destination); };
    }
    refuseIfOpen(path);
    const QFileInfo existing(destination);
    std::optional<QString> trashed;
    if (existing.exists() && !existing.isDir()) {
        trashed = trash ? trash(destination) : std::nullopt;
        // The old file is the only copy of the owner's show, so it is never written over.
        if (!trashed)
            throw ToolError{paths::fileName(path) + " could not be moved to the Trash first, so it is left as it was."};
    }
    try {
        save();
    } catch (const WriteError &) {
        if (trashed)
            QFile::rename(*trashed, destination);
        throw;
    }
    return trashed;
}

// The app keeps its show in memory and saves the whole file on its next edit, over anything written here.
void MCPServer::refuseIfOpen(const QString &path) const
{
    // Unknown counts as open: a write the app later saves over is lost without a word.
    const std::optional<QStringList> open = openFiles ? openFiles() : std::nullopt;
    if (!open) {
        throw ToolError{"this server cannot tell whether " + paths::fileName(path) +
                        " is open in the app. Start it from inside the app bundle (.app/Contents/MacOS), not from a "
                        "bare build binary."};
    }
    // The Windows rule: case and NFC/NFD spelling never make another file.
    const QString target = canonical(path);
    for (const QString &file : *open) {
        if (paths::same(canonical(file), target)) {
            throw ToolError{paths::fileName(path) + " is open in " + name +
                            ", and the app's next save would overwrite this change. Ask the user to close the show "
                            "in " +
                            name + " (open another show or quit " + name + "), then retry."};
        }
    }
}
