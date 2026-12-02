#pragma once

#include "editmode.h"

#include <QLineEdit>
#include <QStringList>
#include <QWidget>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

class AppModel;
class EditList;
class PictureInspector;
class QCheckBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
struct Texts;

// An editor text field: it takes every key until Enter or Esc, so a key typed here never reaches the show.
class EditField : public QLineEdit
{
public:
    // keys: the widget that takes the show keys once typing ends; never a field.
    EditField(AppModel *model, QWidget *keys, QWidget *parent);

    const std::optional<Field> &field() const { return m_field; }
    void setField(const Field &field);
    // The model's draft, unless the operator is typing here.
    void refresh();
    // Enter, Esc or a click elsewhere: the keys drive the show again.
    void endTyping();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    AppModel *m_model;
    QWidget *m_keys;
    std::optional<Field> m_field;
};

// The editor under the cue list: list header buttons, edit list, add bar, item inspector, picture inspector.
class EditorPanel : public QWidget
{
public:
    // Runs a file picker, the only modal window, where the Mac app allows one; empty when refused or cancelled.
    using Modal = std::function<QStringList(bool rehearsalOnly, const std::function<QStringList()> &dialog)>;

    // keys: the widget that takes the show keys, where the focus goes when typing ends.
    EditorPanel(AppModel *model, QWidget *keys, Modal modal, QWidget *parent);

    // After Open: New movie, New concert, then Edit at the far end.
    void fillHeader(QHBoxLayout *header);
    // Unlock editing, or Lock while unlocked, at the end of the concert banner.
    void attachLock(QLabel *banner);
    // The list header has something to show: rehearsal, or an editable show.
    bool headerShown() const;
    void refresh(const Texts &s);
    // A field being typed in commits and gives the keys back, as Enter does.
    void endTyping();

protected:
    // A click anywhere but the field being typed in ends the typing, as Enter does.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct FormRow
    {
        QLabel *label = nullptr;
        QWidget *widget = nullptr;
    };

    QWidget *buildAddBar();
    QWidget *buildInspector();
    FormRow addRow(QGridLayout *grid, QWidget *widget);
    EditField *addField(QGridLayout *grid, FormRow *row);
    void showRow(const FormRow &row, bool shown, const QString &label = {});
    void showField(EditField *field, const FormRow &row, const std::optional<Field> &key, const QString &label,
                   const QString &placeholder = {});
    void endTypingIn(QWidget *widget);
    QString showFolder() const;
    void newMovie();
    void newConcert();
    void addClips();
    void addMovie();
    void choosePicture(int number);

    AppModel *m_model;
    QWidget *m_keys;
    Modal m_modal;
    QPushButton *m_newMovie = nullptr;
    QPushButton *m_newConcert = nullptr;
    QPushButton *m_edit = nullptr;
    QPushButton *m_lock = nullptr;
    QScrollArea *m_scroll = nullptr;
    EditList *m_list = nullptr;
    std::pair<std::optional<int>, std::optional<int>> m_revealed;
    QPushButton *m_addClip = nullptr;
    QPushButton *m_addBlack = nullptr;
    QPushButton *m_addBreak = nullptr;
    QPushButton *m_addLogo = nullptr;
    QPushButton *m_addMovie = nullptr;
    FormRow m_showTitleRow;
    EditField *m_showTitle = nullptr;
    QWidget *m_divider = nullptr;
    FormRow m_clipTitleRow;
    EditField *m_clipTitle = nullptr;
    FormRow m_briefRow;
    EditField *m_brief = nullptr;
    FormRow m_plannedEndRow;
    EditField *m_plannedEnd = nullptr;
    FormRow m_tailRow;
    EditField *m_tail = nullptr;
    FormRow m_breakTextRow;
    EditField *m_breakText = nullptr;
    FormRow m_breakMinutesRow;
    EditField *m_breakMinutes = nullptr;
    FormRow m_countdownRow;
    QCheckBox *m_countdown = nullptr;
    FormRow m_logoRow;
    std::vector<QPushButton *> m_logos;
    FormRow m_movieTitleRow;
    EditField *m_movieTitle = nullptr;
    QLabel *m_nothing = nullptr;
    PictureInspector *m_pictures = nullptr;
};
