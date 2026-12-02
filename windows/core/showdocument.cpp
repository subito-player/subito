#include "showdocument.h"

#include "paths.h"

#include <QFileInfo>
#include <set>
#include <tuple>

bool ShowDocument::Origin::operator<(const Origin &other) const
{
    return std::tie(concert, movie, item) < std::tie(other.concert, other.movie, other.item);
}

ShowDocument::ShowDocument(const LoadedConcert &loaded)
    : m_url(loaded.url), m_concert(loaded.concert), m_movies(loaded.movies)
{
    rebuild();
}

ShowDocument::ShowDocument(const Movie &movie, const QString &url) : m_url(url), m_movies{{url, movie}}
{
    rebuild();
}

static bool isFolder(const QString &path)
{
    const QString found = paths::existing(path);
    return !found.isEmpty() && QFileInfo(found).isDir();
}

ShowDocument ShowDocument::load(const QString &path)
{
    if (!isFolder(path) && paths::fileName(path).endsWith(QLatin1String(".concert.json")))
        return ShowDocument(ShowLoader::loadConcert(path));
    const auto [file, movie] = ShowLoader::openMovie(path);
    return ShowDocument(movie, file);
}

ShowDocument ShowDocument::loadReadOnly(const QString &path)
{
    if (isFolder(path)) {
        const QString file = ShowLoader::movieFile(path);
        const bool exists = !paths::existing(file).isEmpty();
        return ShowDocument(exists ? ShowLoader::loadMovie(file) : ShowLoader::movieFromFolder(path), file);
    }
    if (paths::fileName(path).endsWith(QLatin1String(".concert.json")))
        return ShowDocument(ShowLoader::loadConcert(path));
    return ShowDocument(ShowLoader::loadMovie(path), path);
}

QString ShowDocument::title() const
{
    if (m_concert)
        return m_concert->title;
    const auto movie = m_movies.find(m_url);
    return movie == m_movies.end() ? QString() : movie->second.title;
}

std::vector<std::optional<LogoFile>> ShowDocument::logos() const
{
    std::vector<std::optional<LogoFile>> result;
    if (!m_concert)
        return result;
    for (const auto &logo : m_concert->logos) {
        if (!logo || logo->path.isEmpty()) {
            result.push_back(std::nullopt);
            continue;
        }
        const QString file = ShowLoader::resolve(logo->path, m_url);
        result.push_back(LogoFile{logo->loops ? LogoFile::Kind::loop : LogoFile::Kind::image, file});
    }
    return result;
}

std::optional<Item> ShowDocument::item(const Place &place) const
{
    const auto list = items(place.file);
    if (!list || place.index < 0 || size_t(place.index) >= list->size())
        return std::nullopt;
    return (*list)[place.index];
}

bool ShowDocument::isLocked(const Place &place, std::optional<int> live) const
{
    if (!live || *live < 0 || size_t(*live) >= m_origins.size())
        return false;
    const Origin &origin = m_origins[*live];
    if (isConcert(place.file))
        return origin.concert == place.index;
    return origin.movie == place.file && origin.item == place.index;
}

std::optional<Place> ShowDocument::insertionPlace(Addition addition, const std::optional<Place> &selected) const
{
    const std::optional<Place> chosen = selected && item(*selected) ? selected : std::nullopt;
    switch (addition) {
    case Addition::item:
        if (!chosen)
            return end(m_url);
        return Place{chosen->file, chosen->index + 1};
    case Addition::clip: {
        if (chosen && !isConcert(chosen->file))
            return Place{chosen->file, chosen->index + 1};
        if (chosen) {
            if (const auto movie = movieURL(*item(*chosen)))
                return end(*movie);
        }
        std::set<QString> files;
        for (const Row &row : m_rows) {
            if (row.movie)
                files.insert(*row.movie);
        }
        if (files.size() != 1)
            return std::nullopt;
        return end(*files.begin());
    }
    case Addition::movie:
        break;
    }
    if (!m_concert)
        return std::nullopt;
    if (chosen && isConcert(chosen->file))
        return Place{m_url, chosen->index + 1};
    if (chosen) {
        for (size_t index = 0; index < m_concert->items.size(); ++index) {
            if (movieURL(m_concert->items[index]) == chosen->file)
                return Place{m_url, int(index) + 1};
        }
    }
    return end(m_url);
}

std::optional<Place> ShowDocument::dropPlace(const Place &source, const Row &row) const
{
    if (!row.place)
        return std::nullopt;
    if (row.place->file == source.file)
        return row.place;
    if (!isConcert(source.file) || row.kind != Row::Kind::cue || row.number < 0 ||
        size_t(row.number) >= m_origins.size() || !m_origins[row.number].concert)
        return std::nullopt;
    return Place{m_url, *m_origins[row.number].concert};
}

// Blank is nullopt, anything else trimmed.
static std::optional<QString> text(const QString &value)
{
    const QString trimmed = value.trimmed();
    return trimmed.isEmpty() ? std::nullopt : std::optional(trimmed);
}

static std::vector<std::optional<int>> oldOrder(size_t count)
{
    std::vector<std::optional<int>> order;
    for (size_t index = 0; index < count; ++index)
        order.push_back(int(index));
    return order;
}

template <typename T> static T removed(std::vector<T> &list, size_t index)
{
    T value = list[index];
    list.erase(list.begin() + qsizetype(index));
    return value;
}

EditOutcome ShowDocument::apply(const Edit &edit, std::optional<int> live) const
{
    const Place &place = edit.place;
    switch (edit.kind) {
    case Edit::Kind::insert:
        return insert({edit.item}, place);
    case Edit::Kind::insertClips: {
        std::vector<Item> clips;
        for (const QString &file : edit.files)
            clips.push_back({Item::Kind::clip, Clip{ShowLoader::relativePath(file, place.file)}});
        return insert(clips, place);
    }
    case Edit::Kind::insertMovie: {
        if (!m_concert)
            return EditRefusal::movieInMovie;
        Item ref{Item::Kind::movie};
        ref.movie = ShowLoader::relativePath(edit.file, m_url);
        ShowDocument document = *this;
        // A movie already in the show keeps its in-memory copy, the one the editor saved last.
        document.m_movies.try_emplace(resolve(ref.movie), edit.movie);
        return document.insert({ref}, Place{m_url, edit.number});
    }
    case Edit::Kind::remove: {
        auto list = items(place.file);
        if (!list || place.index < 0 || size_t(place.index) >= list->size())
            return EditRefusal::noSuchItem;
        if (isLocked(place, live))
            return EditRefusal::liveItemLocked;
        auto order = oldOrder(list->size());
        removed(*list, place.index);
        removed(order, place.index);
        return restructure(place.file, *list, order, std::nullopt);
    }
    case Edit::Kind::move: {
        auto list = items(place.file);
        const int target = edit.number;
        if (!list || place.index < 0 || size_t(place.index) >= list->size() || target < 0 ||
            size_t(target) >= list->size())
            return EditRefusal::noSuchItem;
        if (isLocked(place, live))
            return EditRefusal::liveItemLocked;
        const Item moving = removed(*list, place.index);
        list->insert(list->begin() + target, moving);
        auto order = oldOrder(list->size());
        const std::optional<int> old = removed(order, place.index);
        order.insert(order.begin() + target, old);
        return restructure(place.file, *list, order, Place{place.file, target});
    }
    case Edit::Kind::renameConcert: {
        if (!m_concert)
            return EditRefusal::noSuchItem;
        ShowDocument document = *this;
        document.m_concert->title = edit.text.trimmed();
        return unchanged(document, m_url);
    }
    case Edit::Kind::renameMovie: {
        if (!m_movies.count(edit.file))
            return EditRefusal::noSuchItem;
        ShowDocument document = *this;
        document.m_movies[edit.file].title = edit.text.trimmed();
        document.rebuild();
        return unchanged(document, edit.file);
    }
    case Edit::Kind::renameClip:
    case Edit::Kind::setBrief:
    case Edit::Kind::setClipTimes:
    case Edit::Kind::replaceClipFile: {
        auto current = item(place);
        if (!current || current->kind != Item::Kind::clip)
            return EditRefusal::noSuchItem;
        Clip &clip = current->clip;
        if (edit.kind == Edit::Kind::renameClip) {
            clip.title = text(edit.text);
        } else if (edit.kind == Edit::Kind::setBrief) {
            clip.brief = text(edit.text);
        } else if (edit.kind == Edit::Kind::setClipTimes) {
            clip.plannedEndS = edit.plannedEndS;
            clip.tailS = edit.tailS;
        } else {
            const QString title = clip.resolvedTitle();
            // Only the name changes, so the folder part stays as written, relative or absolute.
            const qsizetype slash = std::max(clip.file.lastIndexOf('/'), clip.file.lastIndexOf('\\'));
            clip.file = clip.file.left(slash + 1) + paths::fileName(edit.file);
            if (clip.resolvedTitle().normalized(QString::NormalizationForm_C) !=
                title.normalized(QString::NormalizationForm_C))
                clip.title = title;
        }
        return modify(place, *current);
    }
    case Edit::Kind::setBreakText:
    case Edit::Kind::setBreak: {
        auto current = item(place);
        if (!current || current->kind != Item::Kind::breakScreen)
            return EditRefusal::noSuchItem;
        if (edit.kind == Edit::Kind::setBreakText) {
            current->breakItem.text = text(edit.text);
        } else {
            current->breakItem.minutes = edit.minutes;
            current->breakItem.countdown = edit.countdown;
        }
        return modify(place, *current);
    }
    case Edit::Kind::setLogo: {
        // Slots are covers only, never a live item.
        const auto current = item(place);
        if (!current || current->kind != Item::Kind::logo || edit.number < 1 || edit.number > logoCount)
            return EditRefusal::noSuchItem;
        Item logo{Item::Kind::logo};
        logo.logo = edit.number;
        return modify(place, logo);
    }
    case Edit::Kind::setPicture:
        break;
    }
    const int number = edit.number;
    if (!m_concert || number < 1 || number > pictureCount)
        return EditRefusal::noSuchItem;
    Concert changed = *m_concert;
    SlotOverride change = edit.change;
    if (change.kind == SlotOverride::Kind::own && change.entry.file.isEmpty()) {
        change = {SlotOverride::Kind::empty};
    } else if (change.kind == SlotOverride::Kind::own) {
        // The file already stored (a rename) stays as written, relative or absolute.
        const SlotOverride stored = pictureOverride(changed, number);
        const bool same =
            stored.kind == SlotOverride::Kind::own && stored.entry.file.normalized(QString::NormalizationForm_C) ==
                                                          change.entry.file.normalized(QString::NormalizationForm_C);
        if (!same)
            change.entry.file = relative(change.entry.file);
    }
    if (number <= logoCount) {
        if (changed.logos.size() < size_t(number))
            changed.logos.resize(number);
        std::optional<Logo> &logo = changed.logos[number - 1];
        switch (change.kind) {
        case SlotOverride::Kind::useDefault:
            logo = std::nullopt;
            break;
        case SlotOverride::Kind::empty:
            logo = Logo::image(QString());
            break;
        case SlotOverride::Kind::own:
            logo = change.entry.logo();
            break;
        }
    } else {
        const size_t index = number - logoCount - 1;
        if (changed.slotOverrides.size() <= index)
            changed.slotOverrides.resize(index + 1);
        changed.slotOverrides[index] = change;
    }
    ShowDocument document = *this;
    document.m_concert = changed.trimmed();
    return unchanged(document, m_url);
}

void ShowDocument::save(const QString &file) const
{
    if (m_concert && file == m_url)
        return ShowLoader::save(*m_concert, file);
    const auto movie = m_movies.find(file);
    if (movie == m_movies.end())
        throw ShowError{ShowError::Kind::fileMissing, file};
    ShowLoader::save(movie->second, file);
}

bool ShowDocument::operator==(const ShowDocument &other) const
{
    return m_url == other.m_url && m_concert == other.m_concert && m_movies == other.m_movies &&
           m_cues == other.m_cues && m_rows == other.m_rows && m_origins == other.m_origins;
}

// --- Editing ---

EditOutcome ShowDocument::insert(const std::vector<Item> &added, const Place &place) const
{
    auto list = items(place.file);
    if (added.empty() || !list || place.index < 0 || size_t(place.index) > list->size())
        return EditRefusal::noSuchItem;
    const bool concertLevel = isConcert(place.file);
    for (const Item &entry : added) {
        if (entry.kind == Item::Kind::clip && concertLevel)
            return EditRefusal::clipInConcert;
        if (entry.kind == Item::Kind::movie && !concertLevel)
            return EditRefusal::movieInMovie;
        if (entry.kind == Item::Kind::movie && !m_movies.count(resolve(entry.movie)))
            return EditRefusal::noSuchItem;
    }
    auto order = oldOrder(list->size());
    list->insert(list->begin() + place.index, added.begin(), added.end());
    order.insert(order.begin() + place.index, added.size(), std::nullopt);
    return restructure(place.file, *list, order, Place{place.file, place.index + int(added.size()) - 1});
}

EditOutcome ShowDocument::restructure(const QString &file, const std::vector<Item> &items,
                                      const std::vector<std::optional<int>> &order,
                                      const std::optional<Place> &touched) const
{
    ShowDocument document = *this;
    document.setItems(items, file);
    std::map<int, int> moved;
    for (size_t index = 0; index < order.size(); ++index) {
        if (order[index])
            moved.try_emplace(*order[index], int(index));
    }
    std::map<Origin, int> lookup;
    for (size_t index = 0; index < document.m_origins.size(); ++index)
        lookup.try_emplace(document.m_origins[index], int(index));
    std::vector<std::optional<int>> indexMap;
    for (Origin origin : m_origins) {
        const auto map = [&]() -> std::optional<int> {
            if (isConcert(file) && origin.concert) {
                const auto found = moved.find(*origin.concert);
                if (found == moved.end())
                    return std::nullopt;
                origin.concert = found->second;
            }
            if (origin.movie == file && origin.item) {
                const auto found = moved.find(*origin.item);
                if (found == moved.end())
                    return std::nullopt;
                origin.item = found->second;
            }
            const auto found = lookup.find(origin);
            return found == lookup.end() ? std::nullopt : std::optional(found->second);
        };
        indexMap.push_back(map());
    }
    return EditResult{document, indexMap, {file}, touched};
}

EditOutcome ShowDocument::modify(const Place &place, const Item &item) const
{
    auto list = items(place.file);
    if (!list || place.index < 0 || size_t(place.index) >= list->size())
        return EditRefusal::noSuchItem;
    (*list)[place.index] = item;
    ShowDocument document = *this;
    document.setItems(*list, place.file);
    EditResult result = unchanged(document, place.file);
    result.touched = place;
    return result;
}

// Same cues in the same places: every cue keeps its index.
EditResult ShowDocument::unchanged(const ShowDocument &document, const QString &file) const
{
    return EditResult{document, oldOrder(m_cues.size()), {file}, std::nullopt};
}

QString ShowDocument::relative(const QString &path) const
{
    return ShowLoader::relativePath(ShowLoader::resolve(path, m_url), m_url);
}

// --- Structure ---

bool ShowDocument::isConcert(const QString &file) const
{
    return m_concert && file == m_url;
}

std::optional<std::vector<Item>> ShowDocument::items(const QString &file) const
{
    if (isConcert(file))
        return m_concert->items;
    const auto movie = m_movies.find(file);
    return movie == m_movies.end() ? std::nullopt : std::optional(movie->second.items);
}

Place ShowDocument::end(const QString &file) const
{
    const auto list = items(file);
    return Place{file, list ? int(list->size()) : 0};
}

QString ShowDocument::resolve(const QString &movie) const
{
    return ShowLoader::resolve(movie, m_url);
}

std::optional<QString> ShowDocument::movieURL(const Item &item) const
{
    return item.kind == Item::Kind::movie ? std::optional(resolve(item.movie)) : std::nullopt;
}

void ShowDocument::setItems(const std::vector<Item> &items, const QString &file)
{
    if (isConcert(file)) {
        m_concert->items = items;
    } else {
        const auto movie = m_movies.find(file);
        if (movie != m_movies.end())
            movie->second.items = items;
    }
    rebuild();
}

void ShowDocument::rebuild()
{
    std::vector<Cue> cues;
    std::vector<Row> rows;
    std::vector<Origin> origins;
    const auto add = [&](const Item &item, std::optional<int> movieIndex, const QString &base, const Place &place,
                         const Origin &origin) {
        for (const Cue &cue : ShowLoader::cue(item, movieIndex, base)) {
            rows.push_back({Row::Kind::cue, int(cues.size()), {}, place, origin.movie});
            origins.push_back(origin);
            cues.push_back(cue);
        }
    };
    const auto expand = [&](const QString &file, const QString &title, int movieIndex,
                            std::optional<int> concertIndex) {
        const auto movie = m_movies.find(file);
        const std::optional<Place> header = concertIndex ? std::optional(Place{m_url, *concertIndex}) : std::nullopt;
        rows.push_back(
            {Row::Kind::movie, movieIndex, movie == m_movies.end() ? title : movie->second.title, header, file});
        if (movie == m_movies.end())
            return;
        const std::vector<Item> &items = movie->second.items;
        for (size_t index = 0; index < items.size(); ++index)
            add(items[index], movieIndex, file, Place{file, int(index)}, Origin{concertIndex, file, int(index)});
    };
    if (m_concert) {
        int movieIndex = 0;
        for (size_t index = 0; index < m_concert->items.size(); ++index) {
            const Item &item = m_concert->items[index];
            if (item.kind == Item::Kind::movie) {
                expand(resolve(item.movie), item.movie, movieIndex, int(index));
                ++movieIndex;
            } else {
                add(item, std::nullopt, m_url, Place{m_url, int(index)}, Origin{int(index), {}, {}});
            }
        }
    } else {
        expand(m_url, paths::fileName(m_url), 0, std::nullopt);
    }
    m_cues = std::move(cues);
    m_rows = std::move(rows);
    m_origins = std::move(origins);
}
