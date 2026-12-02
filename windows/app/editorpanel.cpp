#include "editorpanel.h"

#include "appmodel.h"
#include "editlist.h"
#include "editstyle.h"
#include "inspector.h"
#include "paths.h"

#include <QApplication>
#include <QCheckBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
const int labelWidth = 130;

void setText(QLabel *label, const QString &text)
{
    if (label->text() != text)
        label->setText(text);
}

void setText(QPushButton *button, const QString &text)
{
    if (button->text() != text)
        button->setText(text);
}

QWidget *divider(QWidget *parent)
{
    auto *line = new QWidget(parent);
    line->setFixedHeight(1);
    line->setAttribute(Qt::WA_StyledBackground);
    line->setStyleSheet(QString("background:%1;").arg(EditStyle::line.name()));
    return line;
}

QString patterns(const QStringList &extensions)
{
    QStringList result;
    for (const QString &extension : extensions)
        result << "*." + extension;
    return result.join(' ');
}

QStringList videoExtensions()
{
    return ShowLoader::playableExtensions + ShowLoader::convertibleExtensions;
}

// What the picture inspector offers: any image Qt decodes here, or a video that loops.
QStringList pictureExtensions()
{
    QStringList result;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        result << QString::fromLatin1(format).toLower();
    result.removeDuplicates();
    return result + ShowLoader::playableExtensions;
}
} // namespace

EditField::EditField(AppModel *model, QWidget *keys, QWidget *parent) : QLineEdit(parent), m_model(model), m_keys(keys)
{
    // An open menu would take Enter and the arrows, as the system menu would.
    setContextMenuPolicy(Qt::NoContextMenu);
    setFocusPolicy(Qt::ClickFocus);
    setStyleSheet(
        QString("QLineEdit { background:%1; color:%2; border:1px solid %3; border-radius:4px; "
                "padding:3px 6px; } QLineEdit:focus { border-color:%4; }")
            .arg(EditStyle::raise.name(), EditStyle::fg.name(), EditStyle::line.name(), EditStyle::confirm.name()));
    connect(this, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (m_field)
            m_model->editor().setDraft(*m_field, text);
    });
}

void EditField::setField(const Field &field)
{
    if (m_field == field)
        return;
    endTyping();
    m_field = field;
    refresh();
}

void EditField::refresh()
{
    if (!m_field || hasFocus())
        return;
    const QString text = m_model->editor().draft(*m_field);
    if (this->text() != text)
        setText(text);
}

void EditField::endTyping()
{
    if (!hasFocus())
        return;
    m_keys->setFocus(Qt::OtherFocusReason);
    // Whatever the keys widget did with the focus, the field gives it up.
    if (hasFocus())
        clearFocus();
}

// Every key is the field's, taken here, so nothing typed can reach GO or any other show key.
void EditField::keyPressEvent(QKeyEvent *event)
{
    event->accept();
    if (m_field && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        m_model->editor().commit(*m_field);
        endTyping();
        return;
    }
    if (m_field && event->key() == Qt::Key_Escape) {
        m_model->editor().cancelTyping();
        endTyping();
        refresh();
        return;
    }
    QLineEdit::keyPressEvent(event);
    event->accept();
}

void EditField::focusInEvent(QFocusEvent *event)
{
    QLineEdit::focusInEvent(event);
    if (m_field)
        m_model->editor().focusChanged(*m_field, true);
}

void EditField::focusOutEvent(QFocusEvent *event)
{
    QLineEdit::focusOutEvent(event);
    if (m_field)
        m_model->editor().focusChanged(*m_field, false);
}

EditorPanel::EditorPanel(AppModel *model, QWidget *keys, Modal modal, QWidget *parent)
    : QWidget(parent), m_model(model), m_keys(keys), m_modal(std::move(modal))
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list = new EditList(m_model, m_scroll);
    m_scroll->setWidget(m_list);
    column->addWidget(m_scroll, 1);
    column->addWidget(divider(this));
    column->addWidget(buildAddBar());
    column->addWidget(divider(this));
    column->addWidget(buildInspector());
    qApp->installEventFilter(this);
    // From the real focus, so a field hidden or deleted while typing never leaves the banner up.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        m_model->editor().setTyping(dynamic_cast<EditField *>(now) != nullptr);
    });
    setVisible(false);
}

void EditorPanel::fillHeader(QHBoxLayout *header)
{
    QWidget *parent = header->parentWidget();
    m_newMovie = EditStyle::button(parent);
    m_newConcert = EditStyle::button(parent);
    m_edit = EditStyle::button(parent);
    connect(m_newMovie, &QPushButton::clicked, this, &EditorPanel::newMovie);
    connect(m_newConcert, &QPushButton::clicked, this, &EditorPanel::newConcert);
    connect(m_edit, &QPushButton::clicked, this, [this] { m_model->editor().toggleEditing(); });
    header->addWidget(m_newMovie);
    header->addWidget(m_newConcert);
    header->addStretch();
    header->addWidget(m_edit);
}

void EditorPanel::attachLock(QLabel *banner)
{
    auto *row = new QHBoxLayout(banner);
    row->setContentsMargins(0, 0, 16, 0);
    row->addStretch();
    m_lock = new QPushButton(banner);
    m_lock->setFocusPolicy(Qt::NoFocus);
    m_lock->setCursor(Qt::PointingHandCursor);
    QFont font = EditStyle::font(15, QFont::DemiBold);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    m_lock->setFont(font);
    m_lock->setStyleSheet("QPushButton { background:rgba(0,0,0,64); color:white; border:1px solid "
                          "rgba(255,255,255,153); border-radius:6px; padding:5px 12px; }");
    connect(m_lock, &QPushButton::clicked, this, [this] {
        if (m_model->state().editUnlocked())
            m_model->editor().lockEditing();
        else
            m_model->editor().unlockEditing();
    });
    row->addWidget(m_lock);
}

bool EditorPanel::headerShown() const
{
    return m_model->state().mode() == Mode::rehearsal || (m_model->editor().canEdit() && m_model->document());
}

QWidget *EditorPanel::buildAddBar()
{
    auto *bar = new QWidget(this);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 10, 10, 10);
    row->setSpacing(6);
    m_addClip = EditStyle::button(bar);
    m_addBlack = EditStyle::button(bar);
    m_addBreak = EditStyle::button(bar);
    m_addLogo = EditStyle::button(bar);
    m_addMovie = EditStyle::button(bar);
    connect(m_addClip, &QPushButton::clicked, this, &EditorPanel::addClips);
    connect(m_addBlack, &QPushButton::clicked, this, [this] { m_model->editor().add(Item{Item::Kind::black}); });
    connect(m_addBreak, &QPushButton::clicked, this, [this] {
        Item item{Item::Kind::breakScreen};
        item.breakItem.minutes = 20;
        item.breakItem.countdown = true;
        m_model->editor().add(item);
    });
    connect(m_addLogo, &QPushButton::clicked, this, [this] {
        Item item{Item::Kind::logo};
        item.logo = 1;
        m_model->editor().add(item);
    });
    connect(m_addMovie, &QPushButton::clicked, this, &EditorPanel::addMovie);
    for (QPushButton *button : {m_addClip, m_addBlack, m_addBreak, m_addLogo, m_addMovie})
        row->addWidget(button);
    row->addStretch();
    return bar;
}

QWidget *EditorPanel::buildInspector()
{
    auto *box = new QWidget(this);
    auto *column = new QVBoxLayout(box);
    column->setContentsMargins(12, 12, 12, 12);
    column->setSpacing(8);
    auto *top = new QGridLayout;
    top->setHorizontalSpacing(10);
    m_showTitle = addField(top, &m_showTitleRow);
    column->addLayout(top);
    m_divider = divider(box);
    column->addWidget(m_divider);

    auto *form = new QGridLayout;
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    m_clipTitle = addField(form, &m_clipTitleRow);
    m_brief = addField(form, &m_briefRow);
    m_plannedEnd = addField(form, &m_plannedEndRow);
    m_tail = addField(form, &m_tailRow);
    m_breakText = addField(form, &m_breakTextRow);
    m_breakMinutes = addField(form, &m_breakMinutesRow);
    m_countdown = new QCheckBox(this);
    m_countdown->setFocusPolicy(Qt::NoFocus);
    connect(m_countdown, &QCheckBox::clicked, this, [this](bool on) {
        if (const std::optional<Place> &place = m_model->editor().selection())
            m_model->editor().setCountdown(*place, on);
    });
    m_countdownRow = addRow(form, m_countdown);
    // Logo 1 or 2 only: a slot is never a live item, and preflight warns about an empty one.
    auto *logos = new QWidget(this);
    auto *logoRow = new QHBoxLayout(logos);
    logoRow->setContentsMargins(0, 0, 0, 0);
    logoRow->setSpacing(6);
    for (int number = 1; number <= logoCount; ++number) {
        QPushButton *button = EditStyle::button(logos);
        button->setText(QString::number(number));
        connect(button, &QPushButton::clicked, this, [this, number] {
            const std::optional<Place> &place = m_model->editor().selection();
            if (!place)
                return;
            Edit logo;
            logo.kind = Edit::Kind::setLogo;
            logo.place = *place;
            logo.number = number;
            m_model->editor().edit(logo);
        });
        logoRow->addWidget(button);
        m_logos.push_back(button);
    }
    logoRow->addStretch();
    m_logoRow = addRow(form, logos);
    m_movieTitle = addField(form, &m_movieTitleRow);
    form->setColumnStretch(1, 1);
    column->addLayout(form);
    m_nothing = new QLabel(box);
    m_nothing->setStyleSheet(QString("color:%1;").arg(EditStyle::dim.name()));
    column->addWidget(m_nothing);
    m_pictures = new PictureInspector(m_model, m_keys, [this](int number) { choosePicture(number); }, box);
    column->addWidget(m_pictures);
    return box;
}

EditorPanel::FormRow EditorPanel::addRow(QGridLayout *grid, QWidget *widget)
{
    auto *label = new QLabel(widget->parentWidget());
    label->setTextFormat(Qt::PlainText);
    label->setFixedWidth(labelWidth);
    label->setStyleSheet(QString("color:%1;").arg(EditStyle::dim.name()));
    const int row = grid->rowCount();
    grid->addWidget(label, row, 0);
    grid->addWidget(widget, row, 1);
    return {label, widget};
}

EditField *EditorPanel::addField(QGridLayout *grid, FormRow *row)
{
    auto *field = new EditField(m_model, m_keys, this);
    *row = addRow(grid, field);
    return field;
}

void EditorPanel::showRow(const FormRow &row, bool shown, const QString &label)
{
    row.label->setVisible(shown);
    row.widget->setVisible(shown);
    setText(row.label, label);
}

void EditorPanel::showField(EditField *field, const FormRow &row, const std::optional<Field> &key, const QString &label,
                            const QString &placeholder)
{
    if (!key)
        field->endTyping();
    showRow(row, key.has_value(), label);
    if (!key)
        return;
    field->setField(*key);
    if (field->placeholderText() != placeholder)
        field->setPlaceholderText(placeholder);
    field->refresh();
}

void EditorPanel::endTyping()
{
    endTypingIn(this);
}

void EditorPanel::endTypingIn(QWidget *widget)
{
    auto *field = dynamic_cast<EditField *>(QApplication::focusWidget());
    if (field && widget->isAncestorOf(field))
        field->endTyping();
}

void EditorPanel::refresh(const Texts &s)
{
    const EditMode &editor = m_model->editor();
    const ShowState &state = m_model->state();
    const std::optional<ShowDocument> &document = m_model->document();
    if (m_newMovie) {
        const bool rehearsal = state.mode() == Mode::rehearsal;
        m_newMovie->setVisible(rehearsal);
        m_newConcert->setVisible(rehearsal);
        m_edit->setVisible(editor.canEdit() && document);
        setText(m_newMovie, s.newMovie());
        setText(m_newConcert, s.newConcert());
        setText(m_edit, s.edit());
        EditStyle::style(m_edit, editor.editing());
    }
    if (m_lock)
        setText(m_lock, state.editUnlocked() ? s.lock() : s.unlockEditing());
    if (!editor.editing()) {
        endTypingIn(this);
        setVisible(false);
        return;
    }
    setVisible(true);
    m_list->refresh(s);
    // Only when they move, and only as far as needed, so the list never jumps while the operator scrolls.
    const std::pair<std::optional<int>, std::optional<int>> roles{state.liveIndex(), state.armedIndex()};
    if (roles != m_revealed) {
        m_revealed = roles;
        for (const std::optional<int> &index : {roles.first, roles.second}) {
            if (const std::optional<int> top = index ? m_list->top(*index) : std::nullopt)
                m_scroll->ensureVisible(0, *top + EditList::rowHeight / 2, 0, EditList::rowHeight);
        }
    }

    const bool concert = document && document->concert();
    setText(m_addClip, s.addClip());
    setText(m_addBlack, s.addBlack());
    setText(m_addBreak, s.addBreak());
    setText(m_addLogo, s.addLogo());
    setText(m_addMovie, s.addMovie());
    m_addMovie->setVisible(concert);

    showField(m_showTitle, m_showTitleRow, Field{Field::Kind::showTitle}, concert ? s.concertTitle() : s.movieTitle());
    const std::optional<int> picture = editor.selectedPicture();
    const std::optional<Place> place = picture ? std::nullopt : editor.selection();
    const std::optional<Item> item = place && document ? document->item(*place) : std::nullopt;
    const auto is = [&](Item::Kind kind) { return item && item->kind == kind; };
    const auto at = [&](Field::Kind kind, bool shown) -> std::optional<Field> {
        if (!shown)
            return std::nullopt;
        Field field{kind};
        field.place = *place;
        return field;
    };
    const bool clip = is(Item::Kind::clip);
    showField(m_clipTitle, m_clipTitleRow, at(Field::Kind::clipTitle, clip), s.clipTitle(),
              clip ? Clip{item->clip.file}.resolvedTitle() : QString());
    showField(m_brief, m_briefRow, at(Field::Kind::brief, clip), s.brief(), s.briefPlaceholder());
    showField(m_plannedEnd, m_plannedEndRow, at(Field::Kind::plannedEnd, clip), s.plannedEnd(), "m:ss");
    showField(m_tail, m_tailRow, at(Field::Kind::tail, clip), s.tail(), "m:ss");
    const bool pause = is(Item::Kind::breakScreen);
    showField(m_breakText, m_breakTextRow, at(Field::Kind::breakText, pause), s.breakText(), s.breakTitle());
    showField(m_breakMinutes, m_breakMinutesRow, at(Field::Kind::breakMinutes, pause), s.breakMinutes());
    showRow(m_countdownRow, pause);
    m_countdown->setText(s.countdown());
    if (pause) {
        const QSignalBlocker blocked(m_countdown);
        m_countdown->setChecked(item->breakItem.countdown);
    }
    const bool logo = is(Item::Kind::logo);
    showRow(m_logoRow, logo, s.logoNumber());
    for (int number = 1; number <= int(m_logos.size()); ++number)
        EditStyle::style(m_logos[number - 1], logo && item->logo == number);
    std::optional<Field> movie;
    if (is(Item::Kind::movie)) {
        if (const std::optional<Row> row = editor.selectedRow(); row && row->movie) {
            movie = Field{Field::Kind::movieTitle};
            movie->movie = *row->movie;
        }
    }
    showField(m_movieTitle, m_movieTitleRow, movie, s.movieTitle());
    m_nothing->setVisible(is(Item::Kind::black));
    setText(m_nothing, s.nothingToSet());
    m_divider->setVisible(picture || item);
    if (!picture)
        endTypingIn(m_pictures);
    m_pictures->setVisible(picture.has_value());
    if (picture)
        m_pictures->refresh(s, *picture);
}

bool EditorPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress && watched->isWidgetType()) {
        auto *field = dynamic_cast<EditField *>(QApplication::focusWidget());
        auto *target = static_cast<QWidget *>(watched);
        if (field && target != field && !field->isAncestorOf(target))
            field->endTyping();
    }
    return QWidget::eventFilter(watched, event);
}

QString EditorPanel::showFolder() const
{
    return m_model->document() ? paths::folder(m_model->document()->url()) : QString();
}

// A new or empty folder becomes an empty movie, so one picker covers both ways to start a movie.
void EditorPanel::newMovie()
{
    const Texts s = m_model->texts();
    const QStringList picked = m_modal(true, [&] {
        const QString folder = QFileDialog::getExistingDirectory(window(), s.newMovieMessage(), showFolder());
        return folder.isEmpty() ? QStringList() : QStringList{folder};
    });
    if (!picked.isEmpty())
        m_model->open(picked.first());
}

void EditorPanel::newConcert()
{
    const Texts s = m_model->texts();
    const QString name = s.newConcertName() + ".concert.json";
    const QStringList picked = m_modal(true, [&] {
        const QString start = showFolder().isEmpty() ? name : paths::join(showFolder(), name);
        const QString file =
            QFileDialog::getSaveFileName(window(), s.newConcertMessage(), start, "Subito (*.concert.json)");
        return file.isEmpty() ? QStringList() : QStringList{file};
    });
    if (!picked.isEmpty())
        m_model->editor().createConcert(picked.first());
}

void EditorPanel::addClips()
{
    const Texts s = m_model->texts();
    const QStringList picked = m_modal(false, [&] {
        return QFileDialog::getOpenFileNames(window(), s.addClipsMessage(), showFolder(),
                                             s.videos() + " (" + patterns(videoExtensions()) + ')');
    });
    if (!picked.isEmpty())
        m_model->editor().addClips(picked);
}

// One Windows dialog cannot pick a file or a folder, so a clip stands for its folder.
void EditorPanel::addMovie()
{
    const Texts s = m_model->texts();
    const QStringList picked = m_modal(false, [&] {
        const QString file = QFileDialog::getOpenFileName(window(), s.addMovieMessage(), showFolder(),
                                                          "Subito (*.movie.json " + patterns(videoExtensions()) + ')');
        return file.isEmpty() ? QStringList() : QStringList{file};
    });
    if (picked.isEmpty())
        return;
    const QString path = paths::internal(picked.first());
    m_model->editor().addMovie(EditMode::isVideo(path) ? paths::folder(path) : path);
}

// Starts in the show folder, where a concert pick is stored as a relative path; only these videos loop.
void EditorPanel::choosePicture(int number)
{
    const Texts s = m_model->texts();
    const QStringList picked = m_modal(false, [&] {
        const QString file =
            QFileDialog::getOpenFileName(window(), s.pictureFileMessage(number), showFolder(),
                                         s.picturesAndVideos() + " (" + patterns(pictureExtensions()) + ')');
        return file.isEmpty() ? QStringList() : QStringList{file};
    });
    if (!picked.isEmpty())
        m_model->editor().setPictureFile(number, picked.first());
}
