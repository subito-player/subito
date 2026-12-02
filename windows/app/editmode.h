#pragma once

#include "showdocument.h"
#include "slots.h"

#include <QString>
#include <QStringList>
#include <map>
#include <optional>
#include <variant>

class AppModel;
struct Texts;

// Editor messages for the status line; they fade like notices.
struct EditNotice
{
    enum class Kind {
        refused,
        selectMovie,
        emptyTitle,
        invalidTime,
        invalidMinutes,
        cannotAddMovie,
        concertAsMovie,
        clickSelects,
    };
    Kind kind = Kind::refused;
    EditRefusal refusal = EditRefusal::noSuchItem;
    // cannotAddMovie: the file name, and the show error when there is one.
    QString file;
    std::optional<ShowError> error;

    static EditNotice refusedBy(EditRefusal refusal) { return {Kind::refused, refusal}; }
    bool operator==(const EditNotice &other) const
    {
        return kind == other.kind && refusal == other.refusal && file == other.file && error == other.error;
    }
};

// An inspector field; its place pins a draft to one item, so it never lands on another.
struct Field
{
    enum class Kind {
        showTitle,
        movieTitle,
        clipTitle,
        brief,
        plannedEnd,
        tail,
        breakText,
        breakMinutes,
        pictureName,
    };
    Kind kind = Kind::showTitle;
    Place place;
    // movieTitle: the movie file.
    QString movie;
    // pictureName: 1 to pictureCount.
    int picture = 0;

    bool operator==(const Field &other) const
    {
        return kind == other.kind && place == other.place && movie == other.movie && picture == other.picture;
    }
    bool operator!=(const Field &other) const { return !(*this == other); }
    bool operator<(const Field &other) const;
};

// AppModel.swift's editor: edit mode, selection, press-twice delete and empty, drafts, drops and autosave.
class EditMode
{
public:
    explicit EditMode(AppModel *model) : m_model(model) {}

    bool editing() const { return m_editing; }
    // Rehearsal, or a concert after Unlock editing.
    bool canEdit() const;
    const std::optional<Place> &selection() const { return m_selection; }
    std::optional<Row> selectedRow() const;
    // A logo or slot picked in edit mode; never together with a row selection.
    std::optional<int> selectedPicture() const { return m_selectedPicture; }
    const std::optional<Place> &deletePending() const { return m_deletePending; }
    std::optional<int> emptyPending() const { return m_emptyPending; }
    const std::optional<EditNotice> &notice() const { return m_notice; }
    // A text field has the keyboard: the banner says so and every key goes to the field.
    bool typing() const { return m_typing; }
    bool isLocked(const Place &place) const;
    // A single movie has no concert to save into.
    PictureScope pictureScope() const;
    // The row's name for the delete banner: a movie's title or the cue's title.
    QString name(const Place &place, const Texts &s) const;

    void toggleEditing();
    void unlockEditing();
    void lockEditing();
    void select(const std::optional<Place> &place);
    // Edit mode selects, and says so; outside edit mode false, so the click is the cover key.
    bool clickPicture(int number);
    void selectPicture(int number);
    // A typed name is saved where it was typed for, before the scope changes.
    void setPictureScope(PictureScope scope);
    void setPictureFile(int number, const QString &file);
    void resetPicture(int number);
    // Press twice within the confirm window, like delete.
    void requestEmptyPicture(int number);
    // Press twice within the confirm window; a delete cannot be undone.
    void requestDelete(const Place &place);
    // The token tells our own row drags from text dragged in from other apps.
    QString startDrag(const Place &place);
    void drop(const QString &token, const Row &row);
    void add(const Item &item);
    // File-name order, so NN_ prefixes keep their sequence whatever order the picker or Explorer reports.
    void addClips(const QStringList &files);
    // Explorer files work outside edit mode too, where editing is allowed: dropping them starts editing.
    bool canDropFiles() const;
    bool dropFiles(const QStringList &files);
    // Videos become clips, a movie file or clip folder becomes a movie.
    void addFiles(const QStringList &files);
    void addMovie(const QString &path);
    // Rehearsal only, like Open: an unlocked concert edits the show it has, never swaps it.
    void createConcert(const QString &path);
    // Edit mode only; useDefault and empty both clear it. Applied to the file as it is now, so hand edits stay.
    void setDefaultPicture(int number, const SlotOverride &change);
    void setCountdown(const Place &place, bool on);
    void edit(const Edit &edit);

    QString draft(const Field &field) const;
    void setDraft(const Field &field, const QString &text);
    void focusChanged(const Field &field, bool focused);
    // Esc: the field goes back to the saved value.
    void cancelTyping();
    // Before any other edit, so a draft pinned to a place never outlives the items around it.
    void commitDrafts();
    void commit(const Field &field);
    void setTyping(bool typing);

    // --- AppModel's hooks ---
    // A show was opened: nothing selected, pending or drafted carries over.
    void reset();
    // After every command: a lock ends edit mode and drops what it held.
    void sync();
    void tick(double now);
    // Any press but an engine event.
    void cancelPending();

    static bool isVideo(const QString &path);

private:
    void perform(const Edit &edit);
    void write(const QString &file, const ShowDocument &document);
    bool saveDefaultSlots(const SlotSet &set, bool overBroken);
    // An existing slots.json the app cannot open, or one a newer app wrote, is the owner's file, never a broken one.
    bool defaultSetUsable();
    void writePicture(int number, const PictureChange &change);
    void showNotice(const EditNotice &notice);
    QString value(const Field &field) const;
    std::variant<Edit, EditNotice> change(const Field &field, const QString &text) const;
    std::optional<Clip> clip(const Place &place) const;
    std::optional<BreakItem> breakItem(const Place &place) const;
    void removeSaveProblem(const QString &file);
    void addSaveProblem(const QString &file, const QString &reason);

    AppModel *m_model;
    bool m_editing = false;
    bool m_typing = false;
    std::optional<Place> m_selection;
    std::optional<Place> m_deletePending;
    double m_deletePendingUntil = 0;
    std::optional<int> m_selectedPicture;
    // Back to This concert only on every new picture selection, so the default changes only on purpose.
    PictureScope m_chosenScope = PictureScope::thisConcert;
    std::optional<int> m_emptyPending;
    double m_emptyPendingUntil = 0;
    std::optional<EditNotice> m_notice;
    double m_noticeAt = 0;
    std::map<Field, QString> m_drafts;
    std::optional<Field> m_focusedField;
    // Esc'd until focused again, so the field's own end-of-editing write cannot bring the text back.
    std::optional<Field> m_cancelledField;
    std::optional<std::pair<Place, QString>> m_dragged;
    bool m_appliedUnlock = false;
};
