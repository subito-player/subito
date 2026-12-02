#pragma once

#include "models.h"
#include "showloader.h"

#include <QString>
#include <QStringList>
#include <map>
#include <optional>
#include <variant>
#include <vector>

// An item's file (the concert or a movie) and its index among that file's items.
struct Place
{
    QString file;
    int index = 0;

    bool operator==(const Place &other) const { return file == other.file && index == other.index; }
};

// One line of the control list: a movie header or a cue.
struct Row
{
    enum class Kind { movie, cue };
    Kind kind = Kind::cue;
    // movie: the 0-based movie index, as in Cue.movieIndex; cue: the cue index.
    int number = 0;
    QString title;
    // nullopt for the header of a single open movie, which is no item of any file.
    std::optional<Place> place;
    // The movie file the row belongs to; nullopt for concert-level items.
    std::optional<QString> movie;

    bool operator==(const Row &other) const
    {
        return kind == other.kind && number == other.number && title == other.title && place == other.place &&
               movie == other.movie;
    }
};

enum class EditRefusal { liveItemLocked, movieInMovie, clipInConcert, noSuchItem };

struct Edit
{
    enum class Kind {
        insert,
        insertClips,
        // Into the concert, at that index among its items.
        insertMovie,
        remove,
        move,
        renameConcert,
        renameMovie,
        // Blank goes back to the title from the file name.
        renameClip,
        // Blank removes the brief.
        setBrief,
        // Blank goes back to the default break title.
        setBreakText,
        setClipTimes,
        setBreak,
        setLogo,
        // A converted sibling replaces the clip's file; the list keeps the title it showed.
        replaceClipFile,
        // Picture 1-2 = the concert's Logo 1-2, 3-8 = its slots 1-6. Paths inside the show folder are stored relative.
        setPicture,
    };
    Kind kind = Kind::insert;
    Place place;
    Item item;
    QStringList files;
    Movie movie;
    // insertMovie, renameMovie, replaceClipFile.
    QString file;
    // insertMovie: the concert index; move: the target; setLogo, setPicture: the number.
    int number = 0;
    QString text;
    std::optional<double> plannedEndS;
    std::optional<double> tailS;
    double minutes = 0;
    bool countdown = false;
    SlotOverride change;
};

enum class Addition { clip, item, movie };

struct EditResult;
using EditOutcome = std::variant<EditResult, EditRefusal>;

// The open show plus its movies; every edit returns a new document and leaves this one alone.
class ShowDocument
{
public:
    explicit ShowDocument(const LoadedConcert &loaded);
    ShowDocument(const Movie &movie, const QString &url);

    // These throw ShowError.
    static ShowDocument load(const QString &path);
    // Like load, but nothing is ever written; a folder without a movie file is read in memory.
    static ShowDocument loadReadOnly(const QString &path);

    const QString &url() const { return m_url; }
    const std::optional<Concert> &concert() const { return m_concert; }
    // Keyed by resolved file; a single open movie is keyed by url().
    const std::map<QString, Movie> &movies() const { return m_movies; }
    const std::vector<Cue> &cues() const { return m_cues; }
    const std::vector<Row> &rows() const { return m_rows; }
    QString title() const;
    // The concert's own logos; nullopt where it has none, which shows black.
    std::vector<std::optional<LogoFile>> logos() const;

    std::optional<Item> item(const Place &place) const;
    // The live cue's own item, or the concert entry of the movie it plays from.
    bool isLocked(const Place &place, std::optional<int> live) const;
    // After the selected item in its file; with nothing usable selected, at the end (clips: of the only movie).
    std::optional<Place> insertionPlace(Addition addition, const std::optional<Place> &selected) const;
    // A concert item dropped on a row inside a movie lands on that movie's own concert entry.
    std::optional<Place> dropPlace(const Place &source, const Row &row) const;

    EditOutcome apply(const Edit &edit, std::optional<int> live) const;
    // Throws ShowError (fileMissing) for a file the show does not hold, WriteError when the write fails.
    void save(const QString &file) const;

    bool operator==(const ShowDocument &other) const;

private:
    // Where a flattened cue comes from: its concert entry and, inside a movie, the movie item.
    struct Origin
    {
        std::optional<int> concert;
        std::optional<QString> movie;
        std::optional<int> item;

        bool operator==(const Origin &other) const
        {
            return concert == other.concert && movie == other.movie && item == other.item;
        }
        bool operator<(const Origin &other) const;
    };

    EditOutcome insert(const std::vector<Item> &items, const Place &place) const;
    // order[new index] = the old index of the item now there, nullopt for an inserted one.
    EditOutcome restructure(const QString &file, const std::vector<Item> &items,
                            const std::vector<std::optional<int>> &order, const std::optional<Place> &touched) const;
    EditOutcome modify(const Place &place, const Item &item) const;
    EditResult unchanged(const ShowDocument &document, const QString &file) const;
    QString relative(const QString &path) const;
    bool isConcert(const QString &file) const;
    std::optional<std::vector<Item>> items(const QString &file) const;
    Place end(const QString &file) const;
    QString resolve(const QString &movie) const;
    std::optional<QString> movieURL(const Item &item) const;
    void setItems(const std::vector<Item> &items, const QString &file);
    void rebuild();

    QString m_url;
    std::optional<Concert> m_concert;
    std::map<QString, Movie> m_movies;
    std::vector<Cue> m_cues;
    std::vector<Row> m_rows;
    std::vector<Origin> m_origins;
};

struct EditResult
{
    ShowDocument document;
    // Old flattened cue index -> new index; nullopt when the cue was deleted.
    std::vector<std::optional<int>> indexMap;
    // Files to write.
    QStringList changed;
    // The moved item, the last inserted one, or the changed one.
    std::optional<Place> touched;
};
