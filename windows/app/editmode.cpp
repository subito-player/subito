#include "editmode.h"

#include "appmodel.h"
#include "clock.h"
#include "dropkind.h"
#include "log.h"
#include "paths.h"
#include "preflightrunner.h"

#include <QCollator>
#include <QFile>
#include <QFileInfo>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>

namespace {
QString placeText(const Place &place)
{
    return paths::fileName(place.file) + '#' + QString::number(place.index);
}

QString overrideText(const SlotOverride &change)
{
    switch (change.kind) {
    case SlotOverride::Kind::useDefault:
        return QStringLiteral("default");
    case SlotOverride::Kind::empty:
        return QStringLiteral("empty");
    case SlotOverride::Kind::own:
        break;
    }
    return QString("\"%1\" %2").arg(change.entry.name, paths::fileName(change.entry.file));
}

QString refusalText(EditRefusal refusal)
{
    switch (refusal) {
    case EditRefusal::liveItemLocked:
        return QStringLiteral("liveItemLocked");
    case EditRefusal::movieInMovie:
        return QStringLiteral("movieInMovie");
    case EditRefusal::clipInConcert:
        return QStringLiteral("clipInConcert");
    case EditRefusal::noSuchItem:
        break;
    }
    return QStringLiteral("noSuchItem");
}

// English, for the log; names only, so a log line never carries a whole path list.
QString describe(const Edit &edit)
{
    const QString at = placeText(edit.place);
    switch (edit.kind) {
    case Edit::Kind::insert:
        return QString("insert %1 at %2").arg(edit.item.typeName(), at);
    case Edit::Kind::insertClips:
        return QString("insertClips %1 at %2").arg(edit.files.size()).arg(at);
    case Edit::Kind::insertMovie:
        return QString("insertMovie %1 (%2) at %3").arg(edit.movie.title, edit.file).arg(edit.number);
    case Edit::Kind::remove:
        return "delete " + at;
    case Edit::Kind::move:
        return QString("move %1 to %2").arg(at).arg(edit.number);
    case Edit::Kind::renameConcert:
        return "renameConcert \"" + edit.text + '"';
    case Edit::Kind::renameMovie:
        return QString("renameMovie %1 \"%2\"").arg(paths::fileName(edit.file), edit.text);
    case Edit::Kind::renameClip:
        return QString("renameClip %1 \"%2\"").arg(at, edit.text);
    case Edit::Kind::setBrief:
        return QString("setBrief %1 \"%2\"").arg(at, edit.text);
    case Edit::Kind::setBreakText:
        return QString("setBreakText %1 \"%2\"").arg(at, edit.text);
    case Edit::Kind::setClipTimes: {
        const auto time = [](const std::optional<double> &value) {
            return value ? QString::number(*value) : QStringLiteral("none");
        };
        return QString("setClipTimes %1 planned end %2, tail %3").arg(at, time(edit.plannedEndS), time(edit.tailS));
    }
    case Edit::Kind::setBreak:
        return QString("setBreak %1 %2 min, countdown %3").arg(at).arg(edit.minutes).arg(edit.countdown ? "on" : "off");
    case Edit::Kind::setLogo:
        return QString("setLogo %1 %2").arg(at).arg(edit.number);
    case Edit::Kind::replaceClipFile:
        return QString("replaceClipFile %1 %2").arg(at, paths::fileName(edit.file));
    case Edit::Kind::setPicture:
        break;
    }
    return QString("setPicture %1 %2").arg(edit.number).arg(overrideText(edit.change));
}

Edit makeEdit(Edit::Kind kind, const Place &place)
{
    Edit edit;
    edit.kind = kind;
    edit.place = place;
    return edit;
}

QString clean(const QString &path)
{
    return paths::clean(paths::internal(QFileInfo(paths::internal(path)).absoluteFilePath()));
}
} // namespace

bool Field::operator<(const Field &other) const
{
    return std::make_tuple(kind, place.file, place.index, movie, picture) <
           std::make_tuple(other.kind, other.place.file, other.place.index, other.movie, other.picture);
}

bool EditMode::isVideo(const QString &path)
{
    const QString extension = paths::extension(path).toLower();
    return ShowLoader::playableExtensions.contains(extension) || ShowLoader::convertibleExtensions.contains(extension);
}

bool EditMode::canEdit() const
{
    return m_model->m_state.canEdit();
}

std::optional<Row> EditMode::selectedRow() const
{
    if (!m_selection || !m_model->m_document)
        return std::nullopt;
    for (const Row &row : m_model->m_document->rows()) {
        if (row.place == m_selection)
            return row;
    }
    return std::nullopt;
}

bool EditMode::isLocked(const Place &place) const
{
    return m_model->m_document && m_model->m_document->isLocked(place, m_model->m_state.liveIndex());
}

PictureScope EditMode::pictureScope() const
{
    return m_model->m_document && m_model->m_document->concert() ? m_chosenScope : PictureScope::everyConcert;
}

QString EditMode::name(const Place &place, const Texts &s) const
{
    if (!m_model->m_document)
        return {};
    const std::vector<Cue> &cues = m_model->m_state.cues();
    for (const Row &row : m_model->m_document->rows()) {
        if (!(row.place == place))
            continue;
        if (row.kind == Row::Kind::movie)
            return row.title;
        if (row.number >= 0 && row.number < int(cues.size()))
            return s.title(cues[row.number]);
    }
    return {};
}

void EditMode::toggleEditing()
{
    commitDrafts();
    m_editing = !m_editing && canEdit() && m_model->m_document;
    logLine(m_editing ? "edit mode on" : "edit mode off");
    if (!m_editing) {
        m_selection.reset();
        m_selectedPicture.reset();
        m_deletePending.reset();
        m_emptyPending.reset();
    }
    emit m_model->changed();
}

void EditMode::unlockEditing()
{
    m_model->m_advanced.stopStress("unlock click");
    m_model->send({Command::Kind::unlockEditing});
}

void EditMode::lockEditing()
{
    m_model->m_advanced.stopStress("lock click");
    commitDrafts();
    m_model->send({Command::Kind::lockEditing});
}

void EditMode::select(const std::optional<Place> &place)
{
    if (m_selection == place)
        return;
    commitDrafts();
    m_selection = place;
    m_selectedPicture.reset();
    m_emptyPending.reset();
    emit m_model->changed();
}

bool EditMode::clickPicture(int number)
{
    if (!m_editing)
        return false;
    selectPicture(number);
    showNotice({EditNotice::Kind::clickSelects});
    emit m_model->changed();
    return true;
}

void EditMode::selectPicture(int number)
{
    if (!m_editing || number < 1 || number > pictureCount || m_selectedPicture == number)
        return;
    commitDrafts();
    m_selection.reset();
    m_deletePending.reset();
    m_emptyPending.reset();
    m_selectedPicture = number;
    m_chosenScope = PictureScope::thisConcert;
    emit m_model->changed();
}

void EditMode::setPictureScope(PictureScope scope)
{
    commitDrafts();
    m_emptyPending.reset();
    m_chosenScope = scope;
    emit m_model->changed();
}

void EditMode::setPictureFile(int number, const QString &file)
{
    writePicture(number, {PictureChange::Kind::file, clean(file)});
}

void EditMode::resetPicture(int number)
{
    Edit change = makeEdit(Edit::Kind::setPicture, {});
    change.number = number;
    edit(change);
}

void EditMode::requestEmptyPicture(int number)
{
    m_model->m_advanced.stopStress("empty click");
    m_deletePending.reset();
    const double now = m_model->m_clock();
    if (m_emptyPending != number || !(now < m_emptyPendingUntil)) {
        m_emptyPending = number;
        m_emptyPendingUntil = now + ShowState::confirmWindow;
        emit m_model->changed();
        return;
    }
    m_emptyPending.reset();
    writePicture(number, {PictureChange::Kind::empty});
}

// Drafts first, so a name typed just before a file pick is the name the file keeps.
void EditMode::writePicture(int number, const PictureChange &change)
{
    m_model->m_advanced.stopStress("picture change");
    commitDrafts();
    const std::vector<std::optional<Picture>> &pictures = m_model->m_pictures;
    const std::optional<Picture> shown =
        number >= 1 && number <= int(pictures.size()) ? pictures[number - 1] : std::nullopt;
    const std::optional<Concert> concert =
        m_model->m_document ? m_model->m_document->concert() : std::optional<Concert>();
    const std::optional<PictureWrite> write = Pictures::write(change, number, shown, concert, pictureScope());
    if (!write || (write->defaultSet && !defaultSetUsable()))
        return;
    // The concert's setting first, so the new default file is the one shown when the engine reloads it.
    if (write->concert) {
        Edit picture = makeEdit(Edit::Kind::setPicture, {});
        picture.number = number;
        picture.change = *write->concert;
        edit(picture);
    }
    if (write->defaultSet)
        setDefaultPicture(number, *write->defaultSet);
}

void EditMode::requestDelete(const Place &place)
{
    m_model->m_advanced.stopStress("delete click");
    m_emptyPending.reset();
    const double now = m_model->m_clock();
    if (!(m_deletePending == place) || !(now < m_deletePendingUntil)) {
        m_deletePending = place;
        m_deletePendingUntil = now + ShowState::confirmWindow;
        emit m_model->changed();
        return;
    }
    m_deletePending.reset();
    edit(makeEdit(Edit::Kind::remove, place));
}

QString EditMode::startDrag(const Place &place)
{
    const QString token = "row-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_dragged = std::make_pair(place, token);
    logLine("drag start " + placeText(place));
    return token;
}

// An ignored drop keeps the drag, so the same row can be dropped again.
void EditMode::drop(const QString &token, const Row &row)
{
    if (!m_dragged || m_dragged->second != token) {
        logLine(QString("drop ignored: token mismatch (dragging: %1)").arg(m_dragged ? "yes" : "no"));
        return;
    }
    const Place source = m_dragged->first;
    const std::optional<Place> target =
        m_model->m_document ? m_model->m_document->dropPlace(source, row) : std::nullopt;
    if (!target || *target == source) {
        logLine("drop ignored: " + placeText(source) + " onto " +
                (row.place ? placeText(*row.place) : QStringLiteral("header")));
        return;
    }
    Edit move = makeEdit(Edit::Kind::move, source);
    move.number = target->index;
    edit(move);
}

void EditMode::add(const Item &item)
{
    if (!m_model->m_document)
        return;
    const std::optional<Place> place = m_model->m_document->insertionPlace(Addition::item, m_selection);
    if (!place)
        return;
    Edit insert = makeEdit(Edit::Kind::insert, *place);
    insert.item = item;
    edit(insert);
}

void EditMode::addClips(const QStringList &files)
{
    QStringList clips;
    for (const QString &file : files) {
        if (isVideo(file))
            clips.append(clean(file));
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(clips.begin(), clips.end(), [&](const QString &a, const QString &b) {
        return collator.compare(paths::fileName(a), paths::fileName(b)) < 0;
    });
    if (!canEdit() || clips.isEmpty() || !m_model->m_document)
        return;
    const std::optional<Place> place = m_model->m_document->insertionPlace(Addition::clip, m_selection);
    if (!place) {
        showNotice({EditNotice::Kind::selectMovie});
        emit m_model->changed();
        return;
    }
    Edit insert = makeEdit(Edit::Kind::insertClips, *place);
    insert.files = clips;
    edit(insert);
}

bool EditMode::canDropFiles() const
{
    return canEdit() && m_model->m_document;
}

bool EditMode::dropFiles(const QStringList &files)
{
    logLine(QString("drop of %1 files").arg(files.size()));
    if (!canDropFiles())
        return false;
    if (!m_editing)
        toggleEditing();
    addFiles(files);
    return true;
}

void EditMode::addFiles(const QStringList &files)
{
    QStringList clips;
    for (const QString &file : files) {
        const QString found = paths::existing(file);
        const bool isFolder = !found.isEmpty() && QFileInfo(found).isDir();
        switch (classifyDroppedFile(file, isFolder, isVideo(file))) {
        case DroppedFile::clip:
            clips.append(file);
            break;
        case DroppedFile::movie:
            addMovie(file);
            break;
        case DroppedFile::none:
            logLine("drop ignored: " + paths::fileName(file));
            break;
        }
    }
    addClips(clips);
}

void EditMode::addMovie(const QString &path)
{
    if (!canEdit() || !m_model->m_document)
        return;
    const std::optional<Place> place = m_model->m_document->insertionPlace(Addition::movie, m_selection);
    if (!place) {
        showNotice(EditNotice::refusedBy(EditRefusal::movieInMovie));
        emit m_model->changed();
        return;
    }
    const QString name = paths::fileName(path);
    // A concert used as a movie would stop its own concert from loading.
    if (name.endsWith(QLatin1String(".concert.json"))) {
        showNotice({EditNotice::Kind::concertAsMovie});
        emit m_model->changed();
        return;
    }
    try {
        const auto [file, movie] = ShowLoader::openMovie(clean(path));
        Edit insert = makeEdit(Edit::Kind::insertMovie, {});
        insert.movie = movie;
        insert.file = file;
        insert.number = place->index;
        edit(insert);
    } catch (const ShowError &error) {
        logLine("error: cannot add movie " + path + ": " + error.description());
        EditNotice notice{EditNotice::Kind::cannotAddMovie};
        notice.file = name;
        notice.error = error;
        showNotice(notice);
        emit m_model->changed();
    } catch (const WriteError &error) {
        logLine("error: cannot add movie " + path + ": " + error.message);
        EditNotice notice{EditNotice::Kind::cannotAddMovie};
        notice.file = name;
        showNotice(notice);
        emit m_model->changed();
    }
}

void EditMode::createConcert(const QString &path)
{
    if (m_model->m_state.mode() != Mode::rehearsal)
        return;
    try {
        // A new concert is empty, so it opens ready to edit.
        if (m_model->open(ShowLoader::createConcert(clean(path))) && !m_editing)
            toggleEditing();
    } catch (const WriteError &error) {
        logLine("error: cannot create " + path + ": " + error.message);
        addSaveProblem(paths::fileName(path), error.message);
        emit m_model->changed();
    }
}

void EditMode::setDefaultPicture(int number, const SlotOverride &change)
{
    if (!canEdit() || number < 1 || number > pictureCount)
        return;
    commitDrafts();
    if (!defaultSetUsable())
        return;
    const QString path = m_model->m_settings->file(SlotSet::fileName);
    const auto [fresh, error] = SlotSet::load(path);
    // Changed since the check: load reports an unopenable file as fileMissing, as Swift does; neither is broken.
    if (error && (error->kind == ShowError::Kind::fileMissing || error->kind == ShowError::Kind::unsupportedFormat)) {
        defaultSetUsable();
        return;
    }
    SlotSet set = fresh;
    set.setPicture(number, change);
    logLine(QString("default set: picture %1 -> %2").arg(number).arg(overrideText(change)));
    // A change that changes nothing writes nothing, so a broken file stays as the owner left it.
    const bool saved = !(set == fresh) && saveDefaultSlots(set, error.has_value());
    m_model->removeProblems(Problem::Kind::defaultSet);
    if (error && !saved) {
        Problem problem{Problem::Kind::defaultSet};
        problem.showError = error;
        m_model->m_problems.push_back(problem);
    }
    m_model->m_defaultSlots = set;
    // A picked file is loaded and probed again, so a re-exported picture is not judged by its old copy.
    m_model->refreshPictures(change.kind == SlotOverride::Kind::own);
    if (change.kind == SlotOverride::Kind::own)
        m_model->forgetProbe(number);
    m_model->checkShow();
    emit m_model->changed();
}

// The in-memory set keeps the change either way; the status line says the file is behind.
bool EditMode::saveDefaultSlots(const SlotSet &set, bool overBroken)
{
    const QString path = m_model->m_settings->file(SlotSet::fileName);
    removeSaveProblem(SlotSet::fileName);
    try {
        if (const std::optional<QString> aside = set.save(path, overBroken)) {
            logLine("default set: the broken file was moved to " + *aside);
            m_model->removeProblems(Problem::Kind::defaultSetMoved);
            m_model->m_problems.push_back({Problem::Kind::defaultSetMoved, paths::fileName(*aside)});
        }
        return true;
    } catch (const WriteError &error) {
        logLine("error: cannot save " + path + ": " + error.message);
        addSaveProblem(SlotSet::fileName, error.message);
        return false;
    }
}

bool EditMode::defaultSetUsable()
{
    const QString path = m_model->m_settings->file(SlotSet::fileName);
    m_model->removeProblems(Problem::Kind::defaultSetUnreadable);
    if (!QFileInfo::exists(path))
        return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        logLine("error: cannot read " + path + ": " + file.errorString() + ", the picture change is refused");
        m_model->m_problems.push_back({Problem::Kind::defaultSetUnreadable, SlotSet::fileName});
        emit m_model->changed();
        return false;
    }
    [[maybe_unused]] const auto [set, error] = SlotSet::load(path);
    if (!error || error->kind != ShowError::Kind::unsupportedFormat)
        return true;
    logLine("default set: " + path + " comes from a newer app, the picture change is refused");
    m_model->removeProblems(Problem::Kind::defaultSet);
    Problem problem{Problem::Kind::defaultSet};
    problem.showError = error;
    m_model->m_problems.push_back(problem);
    emit m_model->changed();
    return false;
}

void EditMode::setCountdown(const Place &place, bool on)
{
    commitDrafts();
    const std::optional<BreakItem> item = breakItem(place);
    if (!item)
        return;
    Edit change = makeEdit(Edit::Kind::setBreak, place);
    change.minutes = item->minutes;
    change.countdown = on;
    perform(change);
}

void EditMode::edit(const Edit &edit)
{
    commitDrafts();
    // Places shift with every edit, so an older drag must never move anything.
    m_dragged.reset();
    perform(edit);
}

QString EditMode::draft(const Field &field) const
{
    const auto found = m_drafts.find(field);
    return found == m_drafts.end() ? value(field) : found->second;
}

void EditMode::setDraft(const Field &field, const QString &text)
{
    const auto found = m_drafts.find(field);
    if (field != m_cancelledField && (found == m_drafts.end() || found->second != text))
        m_drafts[field] = text;
}

void EditMode::focusChanged(const Field &field, bool focused)
{
    if (focused) {
        m_focusedField = field;
        m_cancelledField.reset();
        return;
    }
    if (m_focusedField == field)
        m_focusedField.reset();
    commit(field);
}

void EditMode::cancelTyping()
{
    if (!m_focusedField)
        return;
    m_drafts.erase(*m_focusedField);
    m_cancelledField = m_focusedField;
}

void EditMode::commitDrafts()
{
    while (!m_drafts.empty())
        commit(m_drafts.begin()->first);
}

void EditMode::commit(const Field &field)
{
    const auto found = m_drafts.find(field);
    if (found == m_drafts.end())
        return;
    // Copied: `field` may be this very key (commitDrafts passes it), which the erase frees.
    const Field key = found->first;
    const QString text = found->second;
    m_drafts.erase(found);
    if (text == value(key))
        return;
    // The scope, not an Edit, decides where a picture name goes.
    if (key.kind == Field::Kind::pictureName) {
        writePicture(key.picture, {PictureChange::Kind::name, text.trimmed()});
        return;
    }
    const std::variant<Edit, EditNotice> result = change(key, text);
    if (const auto *notice = std::get_if<EditNotice>(&result)) {
        showNotice(*notice);
        emit m_model->changed();
        return;
    }
    perform(std::get<Edit>(result));
}

void EditMode::setTyping(bool typing)
{
    if (typing == m_typing)
        return;
    // Keys typed into a field never reach the runner, so a field taking them stops it.
    if (typing)
        m_model->m_advanced.stopStress("typing");
    m_typing = typing;
    emit m_model->changed();
}

void EditMode::reset()
{
    m_selection.reset();
    m_selectedPicture.reset();
    m_deletePending.reset();
    m_emptyPending.reset();
    m_dragged.reset();
    m_drafts.clear();
    m_focusedField.reset();
}

void EditMode::sync()
{
    const bool unlocked = m_model->m_state.editUnlocked();
    if (unlocked != m_appliedUnlock) {
        m_appliedUnlock = unlocked;
        logLine(unlocked ? "editing unlocked" : "editing locked");
    }
    if (canEdit() || (!m_editing && !m_selection && !m_selectedPicture && m_drafts.empty()))
        return;
    logLine("edit mode off: editing is locked");
    m_editing = false;
    m_selection.reset();
    m_selectedPicture.reset();
    m_deletePending.reset();
    m_emptyPending.reset();
    m_drafts.clear();
}

void EditMode::tick(double now)
{
    if (m_deletePending && now >= m_deletePendingUntil)
        m_deletePending.reset();
    if (m_emptyPending && now >= m_emptyPendingUntil)
        m_emptyPending.reset();
    if (m_notice && now - m_noticeAt >= AppModel::noticeSeconds)
        m_notice.reset();
}

void EditMode::cancelPending()
{
    m_deletePending.reset();
    m_emptyPending.reset();
}

void EditMode::perform(const Edit &edit)
{
    m_model->m_advanced.stopStress("edit");
    if (!canEdit() || !m_model->m_document)
        return;
    const EditOutcome outcome = m_model->m_document->apply(edit, m_model->m_state.liveIndex());
    if (const auto *refusal = std::get_if<EditRefusal>(&outcome)) {
        logLine("edit refused (" + refusalText(*refusal) + "): " + describe(edit));
        showNotice(EditNotice::refusedBy(*refusal));
        emit m_model->changed();
        return;
    }
    const EditResult &result = std::get<EditResult>(outcome);
    logLine("edit " + describe(edit));
    m_model->m_document = result.document;
    const bool picked = edit.kind == Edit::Kind::setPicture && edit.change.kind == SlotOverride::Kind::own;
    m_model->refreshPictures(picked);
    if (picked)
        m_model->forgetProbe(edit.number);
    // Items may have shifted: a pending delete must never land on another item.
    m_deletePending.reset();
    switch (edit.kind) {
    case Edit::Kind::remove:
        m_selection.reset();
        break;
    case Edit::Kind::insert:
    case Edit::Kind::insertClips:
    case Edit::Kind::insertMovie:
    case Edit::Kind::move:
        m_selection = result.touched;
        if (m_selection)
            m_selectedPicture.reset();
        break;
    default:
        break;
    }
    for (const QString &file : result.changed)
        write(file, result.document);
    // The recovered clip keeps its place in the status line as items move.
    if (std::optional<RecoveryNotice> &recovered = m_model->m_recoveryNotice; recovered && recovered->index) {
        const int index = *recovered->index;
        recovered->index = index < int(result.indexMap.size()) ? result.indexMap[index] : std::nullopt;
    }
    m_model->run(m_model->m_state.applyEdit(result.document.cues(), result.indexMap), "edit");
    std::set<QString> clips;
    for (const Cue &cue : m_model->m_state.cues()) {
        if (cue.kind == Cue::Kind::clip)
            clips.insert(cue.url);
    }
    std::vector<LoadError> &errors = m_model->m_loadErrors;
    errors.erase(
        std::remove_if(errors.begin(), errors.end(), [&](const LoadError &error) { return !clips.count(error.file); }),
        errors.end());
    // An added clip is probed and its length learnt again, so a re-exported file is not judged by its old ones.
    std::set<int> kept;
    for (const std::optional<int> &index : result.indexMap) {
        if (index)
            kept.insert(*index);
    }
    const std::vector<Cue> &cues = m_model->m_state.cues();
    for (int index = 0; index < int(cues.size()); ++index) {
        if (kept.count(index) || cues[index].kind != Cue::Kind::clip)
            continue;
        m_model->m_durations.erase(cues[index].url);
        if (m_model->m_preflight)
            m_model->m_preflight->forget(cues[index].url);
    }
    m_model->checkShow();
    emit m_model->changed();
}

// The in-memory show keeps the change either way; the status line says the file is behind.
void EditMode::write(const QString &file, const ShowDocument &document)
{
    const QString name = paths::fileName(file);
    removeSaveProblem(name);
    try {
        document.save(file);
    } catch (const WriteError &error) {
        logLine("error: cannot save " + file + ": " + error.message);
        addSaveProblem(name, error.message);
    } catch (const ShowError &error) {
        logLine("error: cannot save " + file + ": " + error.description());
        addSaveProblem(name, error.description());
    }
}

void EditMode::showNotice(const EditNotice &notice)
{
    logLine("edit notice: " + Texts{Lang::en, &m_model->m_keyMap, m_model->m_pictures}.editNotice(notice));
    m_notice = notice;
    m_noticeAt = m_model->m_clock();
}

QString EditMode::value(const Field &field) const
{
    const std::optional<ShowDocument> &document = m_model->m_document;
    switch (field.kind) {
    case Field::Kind::showTitle:
        return document ? document->title() : QString();
    case Field::Kind::movieTitle: {
        if (!document)
            return {};
        const auto movie = document->movies().find(field.movie);
        return movie == document->movies().end() ? QString() : movie->second.title;
    }
    case Field::Kind::clipTitle:
        return clip(field.place) ? clip(field.place)->title.value_or(QString()) : QString();
    case Field::Kind::brief:
        return clip(field.place) ? clip(field.place)->brief.value_or(QString()) : QString();
    case Field::Kind::plannedEnd:
    case Field::Kind::tail: {
        const std::optional<Clip> found = clip(field.place);
        const std::optional<double> seconds = !found                            ? std::nullopt
                                              : field.kind == Field::Kind::tail ? found->tailS
                                                                                : found->plannedEndS;
        return seconds ? Clock::text(*seconds) : QString();
    }
    case Field::Kind::breakText:
        return breakItem(field.place) ? breakItem(field.place)->text.value_or(QString()) : QString();
    case Field::Kind::breakMinutes:
        return breakItem(field.place) ? QString::number(breakItem(field.place)->minutes, 'g', 6) : QString();
    case Field::Kind::pictureName:
        break;
    }
    const std::vector<std::optional<Picture>> &pictures = m_model->m_pictures;
    const int number = field.picture;
    return number >= 1 && number <= int(pictures.size()) && pictures[number - 1] ? pictures[number - 1]->name
                                                                                 : QString();
}

std::variant<Edit, EditNotice> EditMode::change(const Field &field, const QString &text) const
{
    const QString trimmed = text.trimmed();
    const std::optional<ShowDocument> &document = m_model->m_document;
    Edit result = makeEdit(Edit::Kind::renameClip, field.place);
    result.text = trimmed;
    switch (field.kind) {
    case Field::Kind::showTitle:
        if (!document || trimmed.isEmpty())
            return EditNotice{EditNotice::Kind::emptyTitle};
        result.kind = document->concert() ? Edit::Kind::renameConcert : Edit::Kind::renameMovie;
        result.file = document->url();
        return result;
    case Field::Kind::movieTitle:
        if (trimmed.isEmpty())
            return EditNotice{EditNotice::Kind::emptyTitle};
        result.kind = Edit::Kind::renameMovie;
        result.file = field.movie;
        return result;
    case Field::Kind::clipTitle:
        return result;
    case Field::Kind::brief:
        result.kind = Edit::Kind::setBrief;
        return result;
    case Field::Kind::breakText:
        result.kind = Edit::Kind::setBreakText;
        return result;
    case Field::Kind::plannedEnd:
    case Field::Kind::tail: {
        const std::optional<Clip> found = clip(field.place);
        if (!found)
            return EditNotice::refusedBy(EditRefusal::noSuchItem);
        const std::optional<double> seconds = trimmed.isEmpty() ? std::nullopt : Clock::seconds(trimmed);
        if (!trimmed.isEmpty() && !seconds)
            return EditNotice{EditNotice::Kind::invalidTime};
        result.kind = Edit::Kind::setClipTimes;
        result.plannedEndS = field.kind == Field::Kind::plannedEnd ? seconds : found->plannedEndS;
        result.tailS = field.kind == Field::Kind::tail ? seconds : found->tailS;
        return result;
    }
    case Field::Kind::breakMinutes: {
        const std::optional<BreakItem> item = breakItem(field.place);
        if (!item)
            return EditNotice::refusedBy(EditRefusal::noSuchItem);
        bool ok = false;
        const double minutes = QString(trimmed).replace(',', '.').toDouble(&ok);
        if (!ok || !std::isfinite(minutes) || minutes < 0)
            return EditNotice{EditNotice::Kind::invalidMinutes};
        result.kind = Edit::Kind::setBreak;
        result.minutes = minutes;
        result.countdown = item->countdown;
        return result;
    }
    case Field::Kind::pictureName:
        break;
    }
    // commit saves picture names itself, never through an Edit.
    return EditNotice::refusedBy(EditRefusal::noSuchItem);
}

std::optional<Clip> EditMode::clip(const Place &place) const
{
    const std::optional<Item> item = m_model->m_document ? m_model->m_document->item(place) : std::nullopt;
    return item && item->kind == Item::Kind::clip ? std::optional(item->clip) : std::nullopt;
}

std::optional<BreakItem> EditMode::breakItem(const Place &place) const
{
    const std::optional<Item> item = m_model->m_document ? m_model->m_document->item(place) : std::nullopt;
    return item && item->kind == Item::Kind::breakScreen ? std::optional(item->breakItem) : std::nullopt;
}

void EditMode::removeSaveProblem(const QString &file)
{
    std::vector<Problem> &problems = m_model->m_problems;
    problems.erase(std::remove_if(problems.begin(), problems.end(),
                                  [&](const Problem &problem) {
                                      return problem.kind == Problem::Kind::save && problem.file == file;
                                  }),
                   problems.end());
}

void EditMode::addSaveProblem(const QString &file, const QString &reason)
{
    Problem problem{Problem::Kind::save, file};
    problem.first = reason;
    m_model->m_problems.push_back(problem);
}
