#include "keyspanel.h"

#include "appmodel.h"
#include "editstyle.h"

#include <QEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr int panelWidth = 680;
// Short, as on the Mac, so GO below stays visible; the list scrolls.
constexpr int maxHeight = 420;
} // namespace

KeysPanel::KeysPanel(AppModel *model, QWidget *above, QWidget *parent) : QFrame(parent), m_model(model), m_above(above)
{
    setObjectName("keys");
    setStyleSheet(QString("QFrame#keys { background:%1; border:1px solid %2; border-radius:8px; } "
                          "QLabel { color:%3; font-size:15px; }")
                      .arg(EditStyle::panel.name(), EditStyle::line.name(), EditStyle::fg.name()));
    setFocusPolicy(Qt::NoFocus);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(1, 1, 1, 1);
    column->setSpacing(0);
    m_header = new QWidget(this);
    auto *top = new QHBoxLayout(m_header);
    top->setContentsMargins(14, 14, 14, 14);
    m_title = new QLabel(m_header);
    m_title->setStyleSheet("font-size:17px; font-weight:700;");
    top->addWidget(m_title);
    top->addStretch();
    m_close = EditStyle::button(m_header);
    connect(m_close, &QPushButton::clicked, this, &KeysPanel::toggle);
    top->addWidget(m_close);
    column->addWidget(m_header);
    auto *divider = new QWidget(this);
    divider->setFixedHeight(1);
    divider->setStyleSheet(QString("background:%1;").arg(EditStyle::line.name()));
    column->addWidget(divider);

    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background:transparent; }");
    m_content = new QWidget(scroll);
    m_rows = new QVBoxLayout(m_content);
    m_rows->setContentsMargins(14, 14, 14, 14);
    m_rows->setSpacing(8);
    scroll->setWidget(m_content);
    column->addWidget(scroll, 1);

    hide();
    parent->installEventFilter(this);
    connect(m_model, &AppModel::changed, this, &KeysPanel::refresh);
}

void KeysPanel::toggle()
{
    setVisible(!isVisible());
    if (!isVisible())
        return;
    refresh();
    place();
    raise();
}

bool KeysPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parent() && event->type() == QEvent::Resize && isVisible())
        place();
    return QFrame::eventFilter(watched, event);
}

void KeysPanel::place()
{
    const int top = m_above->geometry().bottom() + 12;
    const int wanted = m_header->sizeHint().height() + 1 + m_content->sizeHint().height() + 2;
    setGeometry(12, top, panelWidth, std::max(120, std::min(maxHeight, wanted)));
}

// Rebuilt only when the language changes: the key map is read once, at launch.
void KeysPanel::refresh()
{
    if (!isVisible())
        return;
    const Texts s = m_model->texts();
    const QString signature = QString::number(int(s.lang));
    if (signature == m_shown)
        return;
    m_shown = signature;
    m_title->setText(s.keys());
    m_close->setText(s.close());
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QFont keyFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    keyFont.setPixelSize(14);
    keyFont.setWeight(QFont::DemiBold);
    for (const CheatSheet::Section &section : m_model->keySections()) {
        auto *heading = new QLabel(section.title.toUpper(), m_content);
        heading->setStyleSheet(
            QString("color:%1; font-size:13px; font-weight:600; padding-top:4px;").arg(EditStyle::dim.name()));
        m_rows->addWidget(heading);
        for (const CheatSheet::Row &row : section.rows) {
            auto *line = new QWidget(m_content);
            auto *layout = new QHBoxLayout(line);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(12);
            auto *keys = new QLabel(row.keys.join("  "), line);
            keys->setTextFormat(Qt::PlainText);
            keys->setFont(keyFont);
            keys->setStyleSheet(QString("QLabel { background:%1; border:1px solid %2; border-radius:4px; "
                                        "padding:1px 6px; font-size:14px; }")
                                    .arg(EditStyle::raise.name(), EditStyle::line.name()));
            keys->setFixedWidth(200);
            keys->setWordWrap(true);
            layout->addWidget(keys, 0, Qt::AlignTop);
            auto *label = new QLabel(row.label, line);
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            layout->addWidget(label, 1);
            m_rows->addWidget(line);
        }
    }
    m_rows->addStretch();
    place();
}
