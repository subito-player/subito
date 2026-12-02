#include "inspector.h"

#include "appmodel.h"
#include "editorpanel.h"
#include "editstyle.h"
#include "paths.h"

#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
const int labelWidth = 130;

QLabel *dimLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setFixedWidth(labelWidth);
    label->setStyleSheet(QString("color:%1;").arg(EditStyle::dim.name()));
    return label;
}

void setText(QLabel *label, const QString &text)
{
    if (label->text() != text)
        label->setText(text);
}

void applyStyle(QWidget *widget, const QString &style)
{
    if (widget->styleSheet() != style)
        widget->setStyleSheet(style);
}

// Never focusable, so the show keys never land on a radio button.
QRadioButton *radio(QWidget *parent)
{
    auto *button = new QRadioButton(parent);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoExclusive(false);
    return button;
}
} // namespace

PictureInspector::PictureInspector(AppModel *model, QWidget *keys, std::function<void(int)> choose, QWidget *parent)
    : QWidget(parent), m_model(model), m_choose(std::move(choose))
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(8);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(8);
    m_title = new QLabel(this);
    m_title->setTextFormat(Qt::PlainText);
    m_title->setFont(EditStyle::font(15, QFont::Bold));
    m_tag = new QLabel(this);
    m_tag->setTextFormat(Qt::PlainText);
    m_tag->setFont(EditStyle::font(9, QFont::Black));
    heading->addWidget(m_title);
    heading->addWidget(m_tag);
    heading->addStretch();
    column->addLayout(heading);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    // First, so a form filled top to bottom saves where it was meant to.
    m_savedForLabel = dimLabel(this);
    auto *scopes = new QVBoxLayout;
    scopes->setSpacing(4);
    m_thisConcert = radio(this);
    m_everyConcert = radio(this);
    m_onlyEvery = new QLabel(this);
    connect(m_thisConcert, &QRadioButton::clicked, this,
            [this] { m_model->editor().setPictureScope(PictureScope::thisConcert); });
    connect(m_everyConcert, &QRadioButton::clicked, this,
            [this] { m_model->editor().setPictureScope(PictureScope::everyConcert); });
    scopes->addWidget(m_thisConcert);
    scopes->addWidget(m_everyConcert);
    scopes->addWidget(m_onlyEvery);
    grid->addWidget(m_savedForLabel, 0, 0, Qt::AlignTop);
    grid->addLayout(scopes, 0, 1);

    m_nameLabel = dimLabel(this);
    m_name = new EditField(m_model, keys, this);
    grid->addWidget(m_nameLabel, 1, 0);
    grid->addWidget(m_name, 1, 1);

    m_fileLabel = dimLabel(this);
    auto *file = new QHBoxLayout;
    file->setSpacing(6);
    m_file = new QLabel(this);
    m_file->setTextFormat(Qt::PlainText);
    m_file->setMinimumWidth(40);
    m_chooseButton = EditStyle::button(this);
    connect(m_chooseButton, &QPushButton::clicked, this, [this] { m_choose(m_number); });
    file->addWidget(m_file, 1);
    file->addWidget(m_chooseButton);
    grid->addWidget(m_fileLabel, 2, 0);
    grid->addLayout(file, 2, 1);

    m_keyLabel = dimLabel(this);
    m_key = new QLabel(this);
    m_key->setTextFormat(Qt::PlainText);
    m_key->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    grid->addWidget(m_keyLabel, 3, 0);
    grid->addWidget(m_key, 3, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    m_backToDefault = EditStyle::button(this);
    m_empty = EditStyle::button(this);
    connect(m_backToDefault, &QPushButton::clicked, this, [this] { m_model->editor().resetPicture(m_number); });
    connect(m_empty, &QPushButton::clicked, this, [this] { m_model->editor().requestEmptyPicture(m_number); });
    buttons->addWidget(m_backToDefault);
    buttons->addWidget(m_empty);
    buttons->addStretch();
    grid->addLayout(buttons, 4, 1);
    grid->setColumnStretch(1, 1);
    column->addLayout(grid);
}

void PictureInspector::refresh(const Texts &s, int number)
{
    m_number = number;
    const EditMode &editor = m_model->editor();
    const std::optional<Picture> &shown = m_model->pictures()[number - 1];
    const std::optional<Concert> concert =
        m_model->document() ? m_model->document()->concert() : std::optional<Concert>();
    const bool own = Pictures::concertOverrides(number, concert);
    const PictureScope scope = editor.pictureScope();
    const bool canEmpty = Pictures::canEmpty(number, shown, m_model->defaultSlots(), concert, scope);

    setText(m_title, s.pictureTitle(number));
    m_tag->setVisible(shown || own);
    setText(m_tag, own ? s.concertTag() : s.defaultTag());
    applyStyle(m_tag, QString("background:%1; color:white; border-radius:3px; padding:1px 4px;")
                          .arg((own ? EditStyle::confirm : EditStyle::line).name()));

    setText(m_savedForLabel, s.savedFor());
    m_thisConcert->setVisible(concert.has_value());
    m_everyConcert->setVisible(concert.has_value());
    m_onlyEvery->setVisible(!concert);
    m_thisConcert->setText(s.thisConcertOnly());
    m_everyConcert->setText(s.everyConcert());
    setText(m_onlyEvery, s.everyConcert());
    {
        const QSignalBlocker thisBlocked(m_thisConcert);
        const QSignalBlocker everyBlocked(m_everyConcert);
        m_thisConcert->setChecked(scope == PictureScope::thisConcert);
        m_everyConcert->setChecked(scope == PictureScope::everyConcert);
    }

    Field name{Field::Kind::pictureName};
    name.picture = number;
    if (!shown)
        m_name->endTyping();
    m_nameLabel->setVisible(shown.has_value());
    m_name->setVisible(shown.has_value());
    setText(m_nameLabel, s.pictureName());
    m_name->setField(name);
    m_name->setPlaceholderText(s.pictureTitle(number));
    m_name->refresh();

    setText(m_fileLabel, s.pictureFile());
    setText(m_file, shown ? paths::fileName(shown->file.url) : s.noPictureFile());
    applyStyle(m_file, QString("color:%1;").arg((shown ? EditStyle::fg : EditStyle::dim).name()));
    m_chooseButton->setText(s.choosePicture());

    setText(m_keyLabel, s.pictureKey());
    setText(m_key, s.key(KeyAction::of(Command::toggleCover(Cover::logo(number)))));

    m_backToDefault->setVisible(own);
    m_backToDefault->setText(s.backToDefault());
    m_empty->setVisible(canEmpty);
    m_empty->setText(s.emptyPicture());
    EditStyle::style(m_empty, editor.emptyPending() == number);
}
