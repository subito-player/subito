#include "controlwindow.h"

#include "advancedpanel.h"
#include "appinfo.h"
#include "displays.h"
#include "editlist.h"
#include "editorpanel.h"
#include "engine/engine.h"
#include "engine/outputwindow.h"
#include "engine/previewwidget.h"
#include "engine/renderhub.h"
#include "keyspanel.h"
#include "log.h"
#include "paths.h"
#include "platform/platform.h"
#include "preflightpanel.h"

#include <QAbstractButton>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <functional>

// Colours from design/control-window.html, as the Mac Palette; the control window is always dark.
namespace Palette {
const QColor bg(0x10, 0x11, 0x14);
const QColor panel(0x17, 0x18, 0x1D);
const QColor raise(0x20, 0x22, 0x2A);
const QColor line(0x30, 0x33, 0x3D);
const QColor fg(0xE3, 0xE5, 0xEA);
const QColor dim(0x8B, 0x90, 0xA0);
const QColor live(0xFF, 0x3B, 0x30);
const QColor liveBg(0x4D, 0x15, 0x13);
const QColor armed(0xFF, 0xB0, 0x20);
const QColor armedBg(0x45, 0x36, 0x0C);
const QColor ok(0x3C, 0xCF, 0x6B);
const QColor warn(0xFF, 0xB0, 0x20);
const QColor go(0x1F, 0x7A, 0x33);
const QColor goLine(0x34, 0xA8, 0x53);
const QColor goKey(0xC9, 0xF0, 0xD2);
const QColor confirm(0x2D, 0x5F, 0xD8);
const QColor unlocked(0xE8, 0x71, 0x0A);
const QColor blackLine(0x77, 0x77, 0x77);
} // namespace Palette

namespace {
QFont uiFont(int pixels, int weight = QFont::Normal, bool mono = false)
{
    QFont result = mono ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QFont();
    result.setPixelSize(pixels);
    result.setWeight(QFont::Weight(weight));
    return result;
}

QString html(const QString &text, const QColor &colour)
{
    return QString("<span style=\"color:%1\">%2</span>").arg(colour.name(), text.toHtmlEscaped());
}

QString tag(const QString &text, const QColor &fill, const QColor &ink)
{
    return QString("<span style=\"background-color:%1;color:%2;font-weight:700\">&nbsp;%3&nbsp;</span>")
        .arg(fill.name(), ink.name(), text.toHtmlEscaped());
}

void applyStyle(QWidget *widget, const QString &style)
{
    if (widget->styleSheet() != style)
        widget->setStyleSheet(style);
}

// The top bar's and the status line's buttons; blue while on or pending.
void styleChip(QPushButton *button, bool on, const QColor &onFill = Palette::confirm)
{
    applyStyle(button, QString("QPushButton { background:%1; color:%2; border:1px solid %3; border-radius:5px; "
                               "padding:3px 10px; font-weight:600; }")
                           .arg(on ? onFill.name() : Palette::raise.name(), on ? "white" : Palette::fg.name(),
                                on ? onFill.name() : Palette::line.name()));
}

QPushButton *chip(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

void setText(QLabel *label, const QString &text)
{
    if (label->text() != text)
        label->setText(text);
}

QString keyText(const Texts &s, const KeyMap &map, const Command &command)
{
    const std::vector<KeyChord> chords = map.chords(KeyAction::of(command));
    return chords.empty() ? QStringLiteral("-") : s.key(chords.front());
}

QString rectText(const QRect &rect)
{
    return QString("%1,%2 %3x%4").arg(rect.x()).arg(rect.y()).arg(rect.width()).arg(rect.height());
}

bool isVideo(const QString &path)
{
    return ShowLoader::playableExtensions.contains(paths::extension(path).toLower());
}

// Rich text cut to `width` pixels; the "…" takes the format of the text it replaces, so colours stay.
QString elidedHtml(const QString &html, const QFont &font, int width)
{
    QTextDocument document;
    document.setDefaultFont(font);
    document.setDocumentMargin(0);
    document.setHtml(html);
    // Lays the line out, so the block below has one.
    document.idealWidth();
    const QString dots(QChar(0x2026));
    const QTextBlock block = document.firstBlock();
    if (!block.layout() || block.layout()->lineCount() == 0)
        return html;
    const QTextLine line = block.layout()->lineAt(0);
    const qreal room = width - QFontMetrics(font).horizontalAdvance(dots);
    int at = line.xToCursor(std::max<qreal>(room, 0), QTextLine::CursorBetweenCharacters);
    while (at > 0 && line.cursorToX(at) > room)
        --at;
    QTextCursor cursor(&document);
    cursor.setPosition(block.position() + at);
    const QTextCharFormat format = cursor.charFormat();
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.insertText(dots, format);
    return document.toHtml();
}
} // namespace

void ElidedLabel::setFullText(const QString &text)
{
    if (text == m_full && m_natural.isValid())
        return;
    m_full = text;
    measure();
}

void ElidedLabel::setPreferredWidth(int width)
{
    m_preferred = width;
    updateGeometry();
}

QSize ElidedLabel::sizeHint() const
{
    const QSize natural = m_natural.isValid() ? m_natural : QLabel::sizeHint();
    return m_preferred > 0 ? QSize(m_preferred, natural.height()) : natural;
}

void ElidedLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    fit();
}

// A style sheet's padding or a new font changes the full text's size.
void ElidedLabel::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
        measure();
}

void ElidedLabel::mousePressEvent(QMouseEvent *event)
{
    if (onClick)
        onClick();
    else
        QLabel::mousePressEvent(event);
}

void ElidedLabel::measure()
{
    if (text() != m_full)
        QLabel::setText(m_full);
    m_natural = QLabel::sizeHint();
    updateGeometry();
    fit();
}

void ElidedLabel::fit()
{
    const int room = contentsRect().width() - 2 * margin();
    QString shown = m_full;
    if (textFormat() == Qt::RichText) {
        QTextDocument document;
        document.setDefaultFont(font());
        document.setDocumentMargin(0);
        document.setHtml(m_full);
        if (document.idealWidth() > room)
            shown = elidedHtml(m_full, font(), room);
    } else {
        shown = fontMetrics().elidedText(m_full, Qt::ElideRight, room);
    }
    if (shown != text())
        QLabel::setText(shown);
}

// Black until the engine is attached, and for good when graphics failed; sized like a preview.
class BlackPreview : public QWidget
{
public:
    explicit BlackPreview(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("background:black;");
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        PreviewWidget::keepWidescreen(this);
    }
};

namespace {
constexpr int pictureThumbHeight = 34;
// The previews give way before the status line does: a 150% laptop panel under the taskbar leaves them this much.
constexpr int previewMinimumHeight = 55;
constexpr int chipTextWidth = 160;

void setText(ElidedLabel *label, const QString &text)
{
    label->setFullText(text);
}
} // namespace

namespace ControlLayout {
KeyLabel keyLabel(const QString &label, bool go, int width)
{
    const int largest = go ? 44 : 17;
    const QFont::Weight weight = go ? QFont::Black : QFont::DemiBold;
    QFont font = uiFont(largest, weight);
    for (int pixels = largest - 1; pixels >= 12 && QFontMetrics(font).horizontalAdvance(label) > width; --pixels)
        font = uiFont(pixels, weight);
    return {font, QFontMetrics(font).elidedText(label, Qt::ElideRight, width)};
}

QFont pictureNameFont()
{
    return uiFont(13, QFont::DemiBold);
}

QFont pictureKeyFont()
{
    return uiFont(12, QFont::Normal, true);
}

PictureLabels pictureLabels(const QRect &inner, bool filled, int nameHeight, int keyHeight)
{
    const int gap = 2;
    const int top = filled ? inner.top() + pictureThumbHeight + 3
                           : inner.top() + (inner.height() - nameHeight - gap - keyHeight) / 2;
    const QRect name(inner.left(), top, inner.width(), nameHeight);
    return {name, QRect(inner.left(), name.bottom() + 1 + gap, inner.width(), keyHeight)};
}
} // namespace ControlLayout

// GO, the transport keys and BLACK: a label over the key that does the same.
class KeyButton : public QAbstractButton
{
public:
    enum class Style { plain, go, black };

    KeyButton(Style style, QWidget *parent) : QAbstractButton(parent), m_style(style)
    {
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(68);
        setSizePolicy(QSizePolicy::Expanding, style == Style::go ? QSizePolicy::Expanding : QSizePolicy::Fixed);
    }

    // Kept out of QAbstractButton's text, where an "&" would become a shortcut; screen readers get it as the name.
    void set(const QString &label, const QString &key, bool on)
    {
        if (label == m_label && key == m_key && on == m_on)
            return;
        m_label = label;
        setAccessibleName(label);
        m_key = key;
        m_on = on;
        update();
    }

    QSize sizeHint() const override { return {90, 68}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor fill = m_style == Style::go ? Palette::go : m_style == Style::black ? Qt::black : Palette::raise;
        const QColor border = m_on                      ? Palette::armed
                              : m_style == Style::go    ? Palette::goLine
                              : m_style == Style::black ? Palette::blackLine
                                                        : Palette::line;
        const double width = m_on ? 3 : 1;
        painter.setPen(QPen(border, width));
        painter.setBrush(isDown() ? fill.lighter(130) : fill);
        painter.drawRoundedRect(QRectF(rect()).adjusted(width / 2, width / 2, -width / 2, -width / 2), 7, 7);
        const bool go = m_style == Style::go;
        const QRect inner = rect().adjusted(ControlLayout::keyPadding, 0, -ControlLayout::keyPadding, 0);
        const ControlLayout::KeyLabel label = ControlLayout::keyLabel(m_label, go, inner.width());
        const QFont keyFont = uiFont(13, QFont::Normal, true);
        const int labelHeight = QFontMetrics(label.font).height();
        const int keyHeight = QFontMetrics(keyFont).height();
        const int top = (height() - labelHeight - 4 - keyHeight) / 2;
        painter.setFont(label.font);
        painter.setPen(m_style == Style::plain ? Palette::fg : QColor(Qt::white));
        painter.drawText(QRect(inner.left(), top, inner.width(), labelHeight), Qt::AlignCenter, label.text);
        painter.setFont(keyFont);
        painter.setPen(go ? Palette::goKey : Palette::dim);
        painter.drawText(QRect(inner.left(), top + labelHeight + 4, inner.width(), keyHeight), Qt::AlignCenter,
                         QFontMetrics(keyFont).elidedText(m_key, Qt::ElideRight, inner.width()));
    }

private:
    Style m_style;
    QString m_label;
    QString m_key;
    bool m_on = false;
};

// Logo 1, Logo 2 and slots 1 to 6: thumbnail, name, key, DEFAULT or CONCERT, dashed when empty.
class PictureButton : public QAbstractButton
{
public:
    struct Look
    {
        bool filled = false;
        QString name;
        QString key;
        QString tag;
        bool own = false;
        // Set but not loadable: a red dot before anyone presses it.
        bool broken = false;
        bool on = false;
        QPixmap thumbnail;
        QString loop;
        // Picked in edit mode for the inspector.
        bool selected = false;

        bool operator==(const Look &other) const
        {
            return filled == other.filled && name == other.name && key == other.key && tag == other.tag &&
                   own == other.own && broken == other.broken && on == other.on &&
                   thumbnail.cacheKey() == other.thumbnail.cacheKey() && loop == other.loop &&
                   selected == other.selected;
        }
    };

    explicit PictureButton(QWidget *parent) : QAbstractButton(parent)
    {
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(88);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void set(const Look &look)
    {
        if (look == m_look)
            return;
        m_look = look;
        update();
    }

    QSize sizeHint() const override { return {90, 88}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const double width = m_look.on ? 3 : 1;
        QPen pen(m_look.on ? Palette::armed : Palette::line, width);
        if (!m_look.filled && !m_look.on)
            pen.setDashPattern({4, 3});
        painter.setPen(pen);
        painter.setBrush(m_look.filled ? (isDown() ? Palette::raise.lighter(130) : Palette::raise)
                                       : QColor(Qt::transparent));
        painter.drawRoundedRect(QRectF(rect()).adjusted(width / 2, width / 2, -width / 2, -width / 2), 7, 7);
        if (m_look.selected) {
            const double inset = m_look.on ? 4 : 1;
            painter.setPen(QPen(Palette::confirm, 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), 7, 7);
        }
        const QRect inner = rect().adjusted(6, 6, -6, -6);
        const QFont nameFont = ControlLayout::pictureNameFont();
        const QFont keyFont = ControlLayout::pictureKeyFont();
        const ControlLayout::PictureLabels labels = ControlLayout::pictureLabels(
            inner, m_look.filled, QFontMetrics(nameFont).height(), QFontMetrics(keyFont).height());
        if (!m_look.filled) {
            painter.setPen(Palette::dim);
            painter.setFont(nameFont);
            painter.drawText(labels.name, Qt::AlignCenter,
                             QFontMetrics(nameFont).elidedText(m_look.name, Qt::ElideRight, inner.width()));
            painter.setFont(keyFont);
            painter.drawText(labels.key, Qt::AlignCenter, m_look.key);
            return;
        }
        const QRect thumb(inner.left(), inner.top(), inner.width(), pictureThumbHeight);
        QPainterPath clip;
        clip.addRoundedRect(thumb, 3, 3);
        painter.fillPath(clip, Qt::black);
        if (!m_look.thumbnail.isNull()) {
            const QSize size = m_look.thumbnail.size().scaled(thumb.size(), Qt::KeepAspectRatio);
            painter.drawPixmap(QRect(thumb.center() - QPoint(size.width() / 2, size.height() / 2), size),
                               m_look.thumbnail);
        } else if (!m_look.loop.isEmpty()) {
            painter.setPen(Palette::fg);
            painter.setFont(uiFont(11, QFont::Black));
            painter.drawText(thumb, Qt::AlignCenter, m_look.loop);
        }
        const QFont tagFont = uiFont(9, QFont::Black);
        const int tagWidth = QFontMetrics(tagFont).horizontalAdvance(m_look.tag) + 8;
        const QRect tagBox(thumb.right() - tagWidth - 1, thumb.top() + 2, tagWidth, 13);
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_look.own ? Palette::confirm : Palette::line);
        painter.drawRoundedRect(tagBox, 3, 3);
        painter.setPen(Qt::white);
        painter.setFont(tagFont);
        painter.drawText(tagBox, Qt::AlignCenter, m_look.tag);
        QRect name = labels.name;
        if (m_look.broken) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(Palette::live);
            painter.drawEllipse(QRect(name.left(), name.center().y() - 4, 8, 8));
            name.setLeft(name.left() + 12);
        }
        painter.setFont(nameFont);
        painter.setPen(m_look.broken ? Palette::live : Palette::fg);
        painter.drawText(name, Qt::AlignLeft | Qt::AlignVCenter,
                         QFontMetrics(nameFont).elidedText(m_look.name, Qt::ElideRight, name.width()));
        painter.setFont(keyFont);
        painter.setPen(Palette::dim);
        painter.drawText(labels.key, Qt::AlignLeft | Qt::AlignVCenter, m_look.key);
    }

private:
    Look m_look;
};

// Movie headers and items; LIVE red, ARMED amber; a click arms the item.
class CueListView : public QWidget
{
public:
    static constexpr int headerHeight = 34;
    static constexpr int rowHeight = 34;

    struct Line
    {
        bool header = false;
        QString number;
        QString label;
        QString meta;
        // 0 none, 1 live, 2 armed.
        int role = 0;
        int cue = -1;
        // Preflight says it cannot play: a red dot after the label.
        bool blocked = false;

        bool operator==(const Line &other) const
        {
            return header == other.header && number == other.number && label == other.label && meta == other.meta &&
                   role == other.role && cue == other.cue && blocked == other.blocked;
        }
    };

    std::function<void(int)> onArm;

    explicit CueListView(QWidget *parent) : QWidget(parent) { setFocusPolicy(Qt::NoFocus); }

    void set(const std::vector<Line> &lines, const QString &placeholder)
    {
        if (lines == m_lines && placeholder == m_placeholder)
            return;
        m_lines = lines;
        m_placeholder = placeholder;
        setMinimumHeight(contentHeight());
        update();
    }

    // The y of the cue's row, for scrolling it into view.
    std::optional<int> top(int cue) const
    {
        int y = 6;
        for (const Line &line : m_lines) {
            if (!line.header && line.cue == cue)
                return y;
            y += line.header ? headerHeight : rowHeight;
        }
        return std::nullopt;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        int y = 6;
        if (!m_placeholder.isEmpty()) {
            painter.setPen(Palette::dim);
            painter.setFont(uiFont(15));
            painter.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                             m_placeholder);
            y += 60;
        }
        for (const Line &line : m_lines) {
            const int height = line.header ? headerHeight : rowHeight;
            const QRect row(0, y, width(), height);
            if (line.header) {
                QFont heading = uiFont(13, QFont::DemiBold);
                heading.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
                painter.setFont(heading);
                painter.setPen(Palette::dim);
                painter.drawText(row.adjusted(14, 14, -14, -4), Qt::AlignLeft | Qt::AlignVCenter,
                                 QFontMetrics(heading).elidedText(line.label, Qt::ElideRight, row.width() - 28));
            } else {
                if (line.role) {
                    painter.fillRect(row, line.role == 1 ? Palette::liveBg : Palette::armedBg);
                    painter.fillRect(QRect(0, y, 4, height), line.role == 1 ? Palette::live : Palette::armed);
                }
                const QFont number = uiFont(15, QFont::DemiBold);
                const QFont meta = uiFont(14);
                const int metaWidth = QFontMetrics(meta).horizontalAdvance(line.meta);
                painter.setFont(number);
                painter.setPen(Palette::dim);
                const int numberWidth = std::max(24, QFontMetrics(number).horizontalAdvance(line.number));
                painter.drawText(QRect(16, y, numberWidth, height), Qt::AlignLeft | Qt::AlignVCenter, line.number);
                const int left = 16 + numberWidth + 10;
                const int right = width() - 14 - metaWidth - 8 - (line.blocked ? 18 : 0);
                painter.setFont(uiFont(17));
                painter.setPen(Palette::fg);
                const QString label = painter.fontMetrics().elidedText(line.label, Qt::ElideRight, right - left);
                painter.drawText(QRect(left, y, right - left, height), Qt::AlignLeft | Qt::AlignVCenter, label);
                if (line.blocked) {
                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(Palette::live);
                    const int dotX = left + painter.fontMetrics().horizontalAdvance(label) + 8;
                    painter.drawEllipse(QRect(dotX, y + height / 2 - 5, 10, 10));
                    painter.restore();
                }
                painter.setFont(meta);
                painter.setPen(Palette::dim);
                painter.drawText(QRect(right + 8, y, metaWidth, height), Qt::AlignRight | Qt::AlignVCenter, line.meta);
            }
            y += height;
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        int y = 6 + (m_placeholder.isEmpty() ? 0 : 60);
        for (const Line &line : m_lines) {
            const int height = line.header ? headerHeight : rowHeight;
            if (event->position().y() >= y && event->position().y() < y + height) {
                if (!line.header && onArm)
                    onArm(line.cue);
                return;
            }
            y += height;
        }
    }

private:
    int contentHeight() const
    {
        int height = 12 + (m_placeholder.isEmpty() ? 0 : 60);
        for (const Line &line : m_lines)
            height += line.header ? headerHeight : rowHeight;
        return height;
    }

    std::vector<Line> m_lines;
    QString m_placeholder;
};

// The live clip's track with planned-end and tail markers, and the times under it.
class ProgressView : public QWidget
{
public:
    struct Look
    {
        bool shown = false;
        double fraction = 0;
        std::vector<std::pair<double, QColor>> markers;
        QString position;
        QString caption;
        QString remaining;
        QString clipEnd;

        bool operator==(const Look &other) const
        {
            return shown == other.shown && fraction == other.fraction && markers == other.markers &&
                   position == other.position && caption == other.caption && remaining == other.remaining &&
                   clipEnd == other.clipEnd;
        }
    };

    explicit ProgressView(QWidget *parent) : QWidget(parent) { setFixedHeight(80); }

    void set(const Look &look)
    {
        if (look == m_look)
            return;
        m_look = look;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_look.shown)
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto unit = [](double value) { return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0; };
        const QRectF track(0, 6, width(), 18);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Palette::raise);
        painter.drawRoundedRect(track, 4, 4);
        painter.setBrush(Palette::live);
        painter.drawRoundedRect(QRectF(0, 6, width() * unit(m_look.fraction), 18), 4, 4);
        for (const auto &[at, colour] : m_look.markers)
            painter.fillRect(QRectF(width() * unit(at) - 1.5, 0, 3, 30), colour);
        const int top = 34;
        painter.setPen(Palette::fg);
        painter.setFont(uiFont(18));
        painter.drawText(QRect(0, top, width() / 3, 46), Qt::AlignLeft | Qt::AlignVCenter, m_look.position);
        const QFont big = uiFont(32, QFont::DemiBold);
        const QFont caption = uiFont(15);
        const int bigWidth = QFontMetrics(big).horizontalAdvance(m_look.remaining);
        const int captionWidth = QFontMetrics(caption).horizontalAdvance(m_look.caption);
        const int left = (width() - captionWidth - 8 - bigWidth) / 2;
        painter.setFont(caption);
        painter.setPen(Palette::dim);
        painter.drawText(QRect(left, top, captionWidth, 46), Qt::AlignLeft | Qt::AlignVCenter, m_look.caption);
        painter.setFont(big);
        painter.setPen(Palette::fg);
        painter.drawText(QRect(left + captionWidth + 8, top, bigWidth, 46), Qt::AlignLeft | Qt::AlignVCenter,
                         m_look.remaining);
        painter.setFont(uiFont(16));
        painter.setPen(Palette::dim);
        painter.drawText(QRect(width() * 2 / 3, top, width() / 3, 46), Qt::AlignRight | Qt::AlignVCenter,
                         m_look.clipEnd);
    }

private:
    Look m_look;
};

ControlWindow::ControlWindow(AppModel *model, DisplayWatcher *watcher, QWidget *parent)
    : QWidget(parent), m_model(model), m_watcher(watcher)
{
    setWindowTitle(AppInfo::name);
    QPalette palette = this->palette();
    palette.setColor(QPalette::Window, Palette::bg);
    palette.setColor(QPalette::WindowText, Palette::fg);
    palette.setColor(QPalette::Text, Palette::fg);
    setPalette(palette);
    setAutoFillBackground(true);
    setFocusPolicy(Qt::StrongFocus);
    setFont(uiFont(15));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(buildTopBar());
    m_modeBanner = new ElidedLabel(this);
    m_modeBanner->setAlignment(Qt::AlignCenter);
    m_modeBanner->setFixedHeight(50);
    QFont banner = uiFont(26, QFont::Black);
    banner.setLetterSpacing(QFont::AbsoluteSpacing, 2);
    m_modeBanner->setFont(banner);
    applyStyle(m_modeBanner, QString("background:%1; color:white;").arg(Palette::live.name()));
    layout->addWidget(m_modeBanner);
    auto *bannerLabel = new ElidedLabel(this);
    bannerLabel->setFixedHeight(40);
    bannerLabel->setTextFormat(Qt::PlainText);
    bannerLabel->setAlignment(Qt::AlignCenter);
    bannerLabel->setFont(uiFont(18, QFont::Bold));
    bannerLabel->onClick = [this] {
        const std::optional<Banner> shown = m_model->banner();
        if (!shown)
            return;
        if (shown->kind == Banner::Kind::focusLost) {
            raise();
            activateWindow();
        } else if (shown->kind == Banner::Kind::confirm && shown->notice.kind == Notice::Kind::confirmQuitClick) {
            m_model->confirmQuitByClick();
        }
    };
    m_banner = bannerLabel;
    layout->addWidget(m_banner);

    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    body->addWidget(buildList(), 3);
    m_editorPanel->attachLock(m_modeBanner);
    auto *divider = new QWidget(this);
    divider->setFixedWidth(1);
    applyStyle(divider, QString("background:%1;").arg(Palette::line.name()));
    body->addWidget(divider);
    auto *right = new QVBoxLayout;
    right->setContentsMargins(16, 16, 16, 16);
    right->setSpacing(16);
    // The previews take the height a screen has to spare, up to 16:9; the stretch below gets the rest.
    right->addWidget(buildPreviews(), 1);
    m_progress = new ProgressView(this);
    right->addWidget(m_progress);
    right->addWidget(buildButtons());
    right->addStretch();
    body->addLayout(right, 7);
    layout->addLayout(body, 1);
    QWidget *statusLine = buildStatusLine();
    layout->addWidget(statusLine);
    m_preflight = new PreflightPanel(m_model, statusLine, this);
    m_keysPanel = new KeysPanel(m_model, m_banner, this);
    m_advancedPanel = new AdvancedPanel(m_model, this, m_banner, statusLine, this);

    connect(m_model, &AppModel::changed, this, &ControlWindow::refresh);
    connect(m_model, &AppModel::languageChanged, this, &ControlWindow::languageChanged);
    connect(m_model, &AppModel::quit, this, [this] {
        close();
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
    });
    m_tick.setInterval(500);
    connect(&m_tick, &QTimer::timeout, this, &ControlWindow::tick);
    m_resizeLog.setSingleShot(true);
    m_resizeLog.setInterval(500);
    connect(&m_resizeLog, &QTimer::timeout, this, [this] { logGeometry("resized"); });
    m_fitCheck.setSingleShot(true);
    m_fitCheck.setInterval(100);
    connect(&m_fitCheck, &QTimer::timeout, this, &ControlWindow::keepOnScreen);
    refresh();
    // Before the engine starts, so a second launch already finds this window to raise.
    winId();
    Platform::markControlWindow(windowHandle(), m_model->texts().shutdownReason(AppInfo::name));
    connect(windowHandle(), &QWindow::screenChanged, this, [this](QScreen *screen) {
        logGeometry("screen changed to " + (screen ? screen->name() : QString("none")));
        m_fitCheck.start();
    });
}

void ControlWindow::attachEngine(Engine *engine, OutputWindow *output)
{
    m_engine = engine;
    m_output = output;
    m_output->setTitle(m_model->texts().outputWindowTitle(AppInfo::name));
    m_livePreview = new PreviewWidget(m_engine->compositor(), {}, m_liveBlack->parentWidget());
    m_nextPreview =
        new PreviewWidget(m_engine->compositor(), [this] { return nextLayer(); }, m_nextBlack->parentWidget());
    for (PreviewWidget *preview : {m_livePreview, m_nextPreview})
        preview->setMinimumHeight(previewMinimumHeight);
    m_previews->replaceWidget(m_liveBlack, m_livePreview);
    m_previews->replaceWidget(m_nextBlack, m_nextPreview);
    delete m_liveBlack;
    delete m_nextBlack;
    m_liveBlack = m_nextBlack = nullptr;
    connect(m_engine->hub(), &RenderHub::frameRendered, this, [this](MpvPlayer *player) {
        const std::optional<Slot> armed = m_model->state().armedSlot();
        if (armed && player == m_engine->player(*armed))
            m_nextPreview->update();
    });
    refresh();
}

QWidget *ControlWindow::buildTopBar()
{
    auto *bar = new QWidget(this);
    bar->setAttribute(Qt::WA_StyledBackground);
    applyStyle(bar,
               QString("background:%1; border-bottom:1px solid %2;").arg(Palette::panel.name(), Palette::line.name()));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(16, 9, 16, 9);
    row->setSpacing(16);
    auto *modes = new QHBoxLayout;
    modes->setSpacing(0);
    m_rehearsal = chip({}, bar);
    m_concert = chip({}, bar);
    connect(m_rehearsal, &QPushButton::clicked, this, [this] { m_model->requestMode(Mode::rehearsal); });
    connect(m_concert, &QPushButton::clicked, this, [this] { m_model->requestMode(Mode::concert); });
    modes->addWidget(m_rehearsal);
    modes->addWidget(m_concert);
    row->addLayout(modes);
    // On a small screen the title gives way first, then the others down to a width that still reads.
    m_title = new ElidedLabel(bar);
    m_title->setTextFormat(Qt::PlainText);
    m_title->setFont(uiFont(17, QFont::DemiBold));
    m_title->setMinimumWidth(120);
    m_title->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    row->addWidget(m_title, 1);
    m_projector = new ElidedLabel(bar);
    m_projector->setTextFormat(Qt::RichText);
    m_projector->setMinimumWidth(160);
    m_projector->setMaximumWidth(320);
    row->addWidget(m_projector);
    m_audio = new ElidedLabel(bar);
    m_audio->setTextFormat(Qt::PlainText);
    m_audio->setFont(uiFont(15, QFont::Bold));
    m_audio->setMinimumWidth(110);
    m_audio->setMaximumWidth(320);
    row->addWidget(m_audio);
    row->addStretch();
    m_updateBadge = chip({}, bar);
    styleChip(m_updateBadge, true);
    m_updateBadge->hide();
    connect(m_updateBadge, &QPushButton::clicked, this, [this] { m_model->openUpdate(); });
    row->addWidget(m_updateBadge);
    m_lastKey = new ElidedLabel(bar);
    m_lastKey->setTextFormat(Qt::RichText);
    // Planned at 320 whatever the key, so a key press never moves the bar.
    m_lastKey->setPreferredWidth(320);
    m_lastKey->setMinimumWidth(80);
    m_lastKey->setMaximumWidth(320);
    row->addWidget(m_lastKey);
    auto *languages = new QHBoxLayout;
    languages->setSpacing(0);
    m_hungarian = chip("HU", bar);
    m_english = chip("EN", bar);
    connect(m_hungarian, &QPushButton::clicked, this, [this] { m_model->setLang(Lang::hu); });
    connect(m_english, &QPushButton::clicked, this, [this] { m_model->setLang(Lang::en); });
    languages->addWidget(m_hungarian);
    languages->addWidget(m_english);
    row->addLayout(languages);
    m_keysButton = chip("?", bar);
    connect(m_keysButton, &QPushButton::clicked, this, [this] {
        m_keysPanel->toggle();
        refresh();
    });
    row->addWidget(m_keysButton);
    return bar;
}

QWidget *ControlWindow::buildList()
{
    auto *panel = new QWidget(this);
    panel->setAttribute(Qt::WA_StyledBackground);
    applyStyle(panel, QString("background:%1;").arg(Palette::panel.name()));
    auto *column = new QVBoxLayout(panel);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_listHeader = new QWidget(panel);
    auto *header = new QHBoxLayout(m_listHeader);
    header->setContentsMargins(12, 6, 12, 6);
    m_open = chip({}, m_listHeader);
    styleChip(m_open, false);
    connect(m_open, &QPushButton::clicked, this, &ControlWindow::chooseShow);
    header->addWidget(m_open);
    m_editorPanel = new EditorPanel(
        m_model, this, [this](bool rehearsalOnly, const auto &dialog) { return pickFiles(rehearsalOnly, dialog); },
        panel);
    m_editorPanel->fillHeader(header);
    column->addWidget(m_listHeader);
    m_scroll = new QScrollArea(panel);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list = new CueListView(m_scroll);
    m_list->onArm = [this](int index) { m_model->armIndex(index); };
    m_scroll->setWidget(m_list);
    new DropTarget(m_model, m_scroll->viewport());
    column->addWidget(m_scroll, 1);
    column->addWidget(m_editorPanel, 1);
    return panel;
}

QWidget *ControlWindow::buildPreviews()
{
    auto *box = new QWidget(this);
    auto *grid = new QGridLayout(box);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(4);
    m_liveLabel = new ElidedLabel(box);
    m_nextLabel = new ElidedLabel(box);
    m_liveBrief = new QLabel(box);
    m_nextBrief = new QLabel(box);
    for (QLabel *label : {m_liveLabel, m_nextLabel}) {
        label->setTextFormat(Qt::RichText);
        label->setFont(uiFont(15, QFont::Bold));
        label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }
    for (QLabel *brief : {m_liveBrief, m_nextBrief}) {
        brief->setTextFormat(Qt::PlainText);
        brief->setFont(uiFont(14));
        brief->setWordWrap(true);
        // Two lines kept even when empty, so the previews below never move.
        brief->setFixedHeight(2 * QFontMetrics(brief->font()).lineSpacing());
        // One long word is clipped rather than widening the window.
        brief->setMinimumWidth(1);
        brief->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        applyStyle(brief, QString("color:%1;").arg(Palette::dim.name()));
    }
    grid->addWidget(m_liveLabel, 0, 0);
    grid->addWidget(m_nextLabel, 0, 1);
    grid->addWidget(m_liveBrief, 1, 0);
    grid->addWidget(m_nextBrief, 1, 1);
    m_liveBlack = new BlackPreview(box);
    m_nextBlack = new BlackPreview(box);
    for (QWidget *black : {m_liveBlack, m_nextBlack})
        black->setMinimumHeight(previewMinimumHeight);
    grid->addWidget(m_liveBlack, 2, 0);
    grid->addWidget(m_nextBlack, 2, 1);
    m_previews = grid;
    m_scrub = new QSlider(Qt::Horizontal, box);
    m_scrub->setFocusPolicy(Qt::NoFocus);
    m_scrub->setRange(0, 1000);
    m_scrub->setPageStep(0);
    connect(m_scrub, &QSlider::sliderMoved, this, [this](int value) {
        const std::optional<PlayTime> time = m_model->armedTime();
        if (time)
            m_scrubAt = time->duration * value / 1000.0;
        refresh();
    });
    connect(m_scrub, &QSlider::sliderReleased, this, [this] {
        const std::optional<double> at = m_scrubAt;
        m_scrubAt.reset();
        if (at)
            m_model->parkAt(*at);
    });
    grid->addWidget(m_scrub, 3, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(2, 1);
    return box;
}

QWidget *ControlWindow::buildButtons()
{
    auto *box = new QWidget(this);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    m_go = new KeyButton(KeyButton::Style::go, box);
    m_go->setFixedWidth(200);
    connect(m_go, &QAbstractButton::clicked, this, [this] { m_model->send({Command::Kind::go}); });
    row->addWidget(m_go);
    auto *rows = new QVBoxLayout;
    rows->setSpacing(6);
    auto *transport = new QHBoxLayout;
    transport->setSpacing(8);
    const std::vector<std::pair<KeyButton::Style, Command>> commands = {
        {KeyButton::Style::plain, {Command::Kind::playPause}},
        {KeyButton::Style::plain, {Command::Kind::restartLive}},
        {KeyButton::Style::plain, Command::seekLive(-30)},
        {KeyButton::Style::plain, Command::seekLive(-5)},
        {KeyButton::Style::plain, Command::seekLive(5)},
        {KeyButton::Style::plain, Command::seekLive(30)},
        {KeyButton::Style::black, Command::toggleCover(Cover::black())},
        {KeyButton::Style::plain, {Command::Kind::toggleMute}},
    };
    for (const auto &[style, command] : commands) {
        auto *button = new KeyButton(style, box);
        connect(button, &QAbstractButton::clicked, this, [this, command = command] { m_model->send(command); });
        transport->addWidget(button);
        m_transport.push_back({button, command});
    }
    rows->addLayout(transport);
    m_picturesHeading = new QLabel(box);
    QFont heading = uiFont(12, QFont::DemiBold);
    heading.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
    m_picturesHeading->setFont(heading);
    applyStyle(m_picturesHeading, QString("color:%1;").arg(Palette::dim.name()));
    rows->addWidget(m_picturesHeading);
    auto *pictures = new QHBoxLayout;
    pictures->setSpacing(8);
    for (int number = 1; number <= pictureCount; ++number) {
        auto *button = new PictureButton(box);
        connect(button, &QAbstractButton::clicked, this, [this, number] { m_model->clickPicture(number); });
        pictures->addWidget(button);
        m_pictures.push_back(button);
    }
    rows->addLayout(pictures);
    row->addLayout(rows, 1);
    return box;
}

QWidget *ControlWindow::buildStatusLine()
{
    auto *line = new QWidget(this);
    line->setAttribute(Qt::WA_StyledBackground);
    applyStyle(line,
               QString("background:%1; border-top:1px solid %2;").arg(Palette::panel.name(), Palette::line.name()));
    auto *row = new QHBoxLayout(line);
    row->setContentsMargins(16, 7, 16, 7);
    row->setSpacing(16);
    auto *status = new ElidedLabel(line);
    // The preflight list, as on the Mac.
    status->onClick = [this] { m_preflight->toggle(); };
    status->setCursor(Qt::PointingHandCursor);
    m_status = status;
    m_status->setFont(uiFont(16, QFont::Medium));
    m_status->setTextFormat(Qt::RichText);
    m_status->setMinimumWidth(120);
    row->addWidget(m_status, 1);
    m_chips = new QHBoxLayout;
    m_chips->setSpacing(6);
    row->addLayout(m_chips);
    return line;
}

void ControlWindow::start()
{
    place();
    m_model->setAudioDevice(Platform::audioDevice());
    activateWindow();
    setFocus();
    m_tick.start();
    logGeometry("start");
}

void ControlWindow::place()
{
    QScreen *screen = m_watcher->controlScreen() ? m_watcher->controlScreen() : QGuiApplication::primaryScreen();
    if (!screen)
        return;
    winId();
    if (windowHandle()->screen() != screen || !isVisible()) {
        logLine("control window: placed on " + screen->name());
        windowHandle()->setScreen(screen);
        move(screen->availableGeometry().topLeft());
    }
    // Windows brings it back maximized, on the new screen, when the operator returns to it.
    if (isMinimized()) {
        logLine("control window: minimized, left so");
        return;
    }
    showMaximized();
}

bool ControlWindow::overflows(Qt::WindowStates states, const QRect &client, const QRect &available,
                              const QSize &minimum)
{
    if (!(states & Qt::WindowMaximized) || states & (Qt::WindowMinimized | Qt::WindowFullScreen))
        return false;
    if (minimum.width() > available.width() || minimum.height() > available.height())
        return false;
    // A pixel either way is rounding at fractional scales.
    return !available.adjusted(-1, -1, 1, 1).contains(client);
}

void ControlWindow::setFitHooks(std::function<QRect()> available, std::function<void(const QRect &)> refit)
{
    m_availableArea = std::move(available);
    m_refit = std::move(refit);
}

// The maximized rectangle set again, never a restore or a show: nothing flashes, nothing takes the focus.
void ControlWindow::keepOnScreen()
{
    QScreen *screen = this->screen();
    if (!screen)
        return;
    const QRect available = m_availableArea ? m_availableArea() : screen->availableGeometry();
    const QSize minimum = minimumSize().expandedTo(minimumSizeHint());
    const QString measured = "client " + rectText(geometry()) + ", available " + rectText(available);
    if (minimum.width() > available.width() || minimum.height() > available.height())
        logLine(QString("control window: minimum %1x%2 is larger than the work area: %3")
                    .arg(minimum.width())
                    .arg(minimum.height())
                    .arg(measured));
    if (!overflows(windowState(), geometry(), available, minimum)) {
        if (m_refits > 0)
            logLine("control window: fits after the refit: " + measured);
        m_refits = 0;
        return;
    }
    // Twice without effect means Windows insists: said once, then left until the window fits again.
    if (m_refits >= 2) {
        if (m_refits++ == 2)
            logLine("control window: still outside its work area, left so: " + measured);
        return;
    }
    ++m_refits;
    // Maximized, the side and bottom borders lie outside the work area and the caption inside it.
    const QMargins frame = windowHandle()->frameMargins();
    const int caption = std::max(0, frame.top() - frame.bottom());
    const QRect target(available.left(), available.top() + caption, available.width(), available.height() - caption);
    logLine(
        QString("control window: refit %1 of 2: %2, client set to %3").arg(m_refits).arg(measured, rectText(target)));
    if (m_refit)
        m_refit(target);
    else
        windowHandle()->setGeometry(target);
}

void ControlWindow::logGeometry(const QString &why)
{
    const Qt::WindowStates states = windowState();
    QStringList state;
    if (states & Qt::WindowMinimized)
        state << "minimized";
    if (states & Qt::WindowMaximized)
        state << "maximized";
    if (states & Qt::WindowFullScreen)
        state << "fullscreen";
    const QScreen *screen = this->screen();
    const QString where =
        screen ? QString("%1 %2, available %3, %4 dpi")
                     .arg(screen->name(), rectText(screen->geometry()), rectText(screen->availableGeometry()))
                     .arg(screen->logicalDotsPerInch())
               : QString("none");
    const QSize minimum = minimumSize().expandedTo(minimumSizeHint());
    logLine(QString("control window: %1: %2, frame %3, client %4, %5x, screen %6, minimum %7x%8; native %9")
                .arg(why, state.isEmpty() ? QString("normal") : state.join('+'), rectText(frameGeometry()),
                     rectText(geometry()))
                .arg(devicePixelRatioF())
                .arg(where)
                .arg(minimum.width())
                .arg(minimum.height())
                .arg(windowHandle() ? Platform::outputRects(windowHandle()) : QString("none")));
}

void ControlWindow::keyPressEvent(QKeyEvent *event)
{
    logLine(QString("key %1%2 (%3)")
                .arg(QKeySequence(event->keyCombination()).toString(), event->isAutoRepeat() ? " repeat" : "",
                     Platform::keyDetails(event)));
    if (m_model->keyPress(KeyPress::from(*event)))
        event->accept();
    else
        event->ignore();
}

void ControlWindow::closeEvent(QCloseEvent *event)
{
    if (m_model->quitConfirmed()) {
        event->accept();
        return;
    }
    // Alt+F4 and the close button count as a Ctrl+Q press, so one stray close never stops the show.
    event->ignore();
    m_model->requestQuitFromSystem("close");
}

void ControlWindow::changeEvent(QEvent *event)
{
    // The file picker takes the keys on purpose; its own banner says so.
    if (event->type() == QEvent::ActivationChange)
        m_model->setFocusLost(!isActiveWindow() && !m_picking);
    if (event->type() == QEvent::WindowStateChange) {
        logGeometry("state changed");
        m_fitCheck.start();
    }
    QWidget::changeEvent(event);
}

bool ControlWindow::event(QEvent *event)
{
    if (event->type() == QEvent::DevicePixelRatioChange) {
        logGeometry("scale changed");
        m_fitCheck.start();
    }
    return QWidget::event(event);
}

void ControlWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_resizeLog.start();
    m_fitCheck.start();
}

bool ControlWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    Platform::logControlEvent(message);
    return QWidget::nativeEvent(eventType, message, result);
}

bool ControlWindow::focusNextPrevChild(bool)
{
    return false;
}

void ControlWindow::languageChanged()
{
    const Texts s = m_model->texts();
    if (m_output)
        m_output->setTitle(s.outputWindowTitle(AppInfo::name));
    if (windowHandle())
        Platform::markControlWindow(windowHandle(), s.shutdownReason(AppInfo::name));
    m_nextBreakIndex.reset();
}

// Rehearsal only: an unlocked concert never swaps its show.
void ControlWindow::chooseShow()
{
    if (m_model->state().mode() != Mode::rehearsal)
        return;
    const Texts s = m_model->texts();
    m_picking = true;
    m_model->setFilePickerOpen(true);
    const QString path = QFileDialog::getOpenFileName(this, s.openMessage(), QString(),
                                                      "Subito (*.concert.json *.movie.json *.mp4 *.mov *.m4v)");
    m_picking = false;
    m_model->setFilePickerOpen(false);
    activateWindow();
    m_model->setFocusLost(!isActiveWindow());
    if (path.isEmpty())
        return;
    // A clip stands for its folder: one Windows dialog cannot pick a file or a folder.
    m_model->open(isVideo(path) ? paths::folder(paths::internal(path)) : path);
}

QStringList ControlWindow::pickFiles(bool rehearsalOnly, const std::function<QStringList()> &dialog)
{
    const ShowState &state = m_model->state();
    if (m_picking || !(rehearsalOnly ? state.mode() == Mode::rehearsal : state.canEdit()))
        return {};
    // A name typed just before the pick is saved first, whatever opened the picker.
    m_editorPanel->endTyping();
    m_model->editor().commitDrafts();
    m_picking = true;
    m_model->setFilePickerOpen(true);
    const QStringList picked = dialog();
    m_picking = false;
    m_model->setFilePickerOpen(false);
    activateWindow();
    m_model->setFocusLost(!isActiveWindow());
    return picked;
}

// Every 0.5 s: the output stays on top and the pointer on the control screen.
void ControlWindow::tick()
{
    // Only a fullscreen output owns its display; a windowed or hidden one leaves it to the cursor.
    const bool fullscreen = m_model->effectivePresentation() == OutputPresentation::fullscreen;
    if (m_output && m_output->isVisible() && fullscreen) {
        const QString coveredBy = Platform::keepOnTop(m_output).join(", ");
        if (coveredBy != m_coveredBy)
            logLine(coveredBy.isEmpty() ? "output: on top again" : "output: covered by " + coveredBy);
        m_coveredBy = coveredBy;
    }
    if (m_watcher->controlScreen() && m_watcher->outputScreen() && fullscreen)
        Platform::clipCursor(m_watcher->controlScreen());
}

std::optional<Compositor::Layer> ControlWindow::nextLayer() const
{
    const ShowState &state = m_model->state();
    if (!m_engine || !state.armedIndex())
        return std::nullopt;
    const Cue &cue = state.cues()[*state.armedIndex()];
    switch (cue.kind) {
    case Cue::Kind::clip:
        return Compositor::Layer{Compositor::Layer::Player, m_engine->player(*state.armedSlot()), {}};
    case Cue::Kind::logo:
        return cue.logo >= 1 && cue.logo <= logoCount ? m_engine->pictureLayer(int(cue.logo)) : std::nullopt;
    case Cue::Kind::breakScreen:
        return m_nextBreak;
    case Cue::Kind::black:
        break;
    }
    return std::nullopt;
}

void ControlWindow::refresh()
{
    const Texts s = m_model->texts();
    refreshTopBar(s);
    refreshBanner(s);
    refreshPreviews(s);
    refreshButtons(s);
    refreshStatus(s);
    m_editorPanel->refresh(s);
}

void ControlWindow::refreshTopBar(const Texts &s)
{
    const ShowState &state = m_model->state();
    const Mode mode = state.mode();
    m_rehearsal->setText(s.rehearsal());
    m_concert->setText(s.concert());
    styleChip(m_rehearsal, mode == Mode::rehearsal);
    styleChip(m_concert, mode == Mode::concert, Palette::live);
    setText(m_title, m_model->title().value_or(s.noShow()));
    const std::optional<OutputStatus> &output = m_model->output();
    QColor dot = Palette::dim;
    QString text;
    if (output && output->mirrored) {
        dot = Palette::live;
        text = html(s.mirroring(), Palette::live);
    } else if (output && output->attached) {
        dot = Palette::ok;
        text =
            html(s.projector(s.display(output->name, m_model->outputDisplay().value_or(0)), output->hz), Palette::dim);
    } else if (output) {
        dot = Palette::live;
        text = "<b>" + html(s.noProjector(), Palette::live) + "</b>";
    }
    // Red still wins; otherwise a rehearsal debug view is never shown as a green projector.
    const OutputPresentation view = m_model->effectivePresentation();
    if (view != OutputPresentation::fullscreen) {
        dot = dot == Palette::ok ? Palette::warn : dot;
        text = "<b>" + html(s.presentation(view), Palette::warn) + "</b> " + text;
    }
    setText(m_projector, html(QString(QChar(0x25CF)), dot) + ' ' + text);
    const bool soundOn = !state.muted();
    setText(m_audio, soundOn ? s.audioOn(m_model->audioDevice()) : s.muted());
    applyStyle(m_audio, QString("background:%1; color:%2; border-radius:4px; padding:3px 8px;")
                            .arg(soundOn ? Palette::warn.name() : Palette::raise.name(),
                                 soundOn ? QString("black") : Palette::dim.name()));
    const std::optional<LastKey> &last = m_model->lastKey();
    QString lastKey = html(s.lastKey(), Palette::dim) + " <code>" +
                      (last ? s.key(last->chord) : QString("-")).toHtmlEscaped() + "</code>";
    if (last)
        lastKey += " → " + s.action(last->result).toHtmlEscaped();
    setText(m_lastKey, lastKey);
    styleChip(m_hungarian, m_model->lang() == Lang::hu);
    styleChip(m_english, m_model->lang() == Lang::en);
    const std::optional<std::pair<AppVersion, QString>> update = m_model->availableUpdate();
    m_updateBadge->setVisible(update.has_value());
    if (update)
        m_updateBadge->setText(s.updateBadge(update->first));
    styleChip(m_keysButton, m_keysPanel->isVisible());
    m_modeBanner->setVisible(mode == Mode::concert);
    setText(m_modeBanner, state.editUnlocked() ? s.unlockedBanner() : s.concertBanner());
    applyStyle(
        m_modeBanner,
        QString("background:%1; color:white;").arg((state.editUnlocked() ? Palette::unlocked : Palette::live).name()));
}

void ControlWindow::refreshBanner(const Texts &s)
{
    const std::optional<Banner> banner = m_model->banner();
    QString text;
    QColor fill = Palette::confirm;
    if (banner) {
        switch (banner->kind) {
        case Banner::Kind::focusLost:
            text = s.focusLost();
            fill = Palette::live;
            break;
        case Banner::Kind::filePicker:
            text = s.filePicker();
            break;
        case Banner::Kind::typing:
            text = s.typing();
            break;
        case Banner::Kind::confirmDelete:
            text = s.confirmDelete(m_model->editor().name(banner->place, s));
            break;
        case Banner::Kind::confirmEmpty:
            text = s.confirmEmpty(s.picture(banner->picture));
            break;
        case Banner::Kind::confirmOutput: {
            QString name = s.automatic();
            for (const DisplayChoice &choice : m_model->displays()) {
                if (banner->output.display && choice.id == *banner->output.display)
                    name = s.display(choice.name, choice.id);
            }
            text = s.confirmOutput(name);
            break;
        }
        case Banner::Kind::confirm:
            text = s.notice(banner->notice);
            if (banner->notice.kind == Notice::Kind::confirmQuitClick) {
                // The concert quit's last step is this click, never a key.
                fill = Palette::live;
                text += "     [ " + s.quitTarget() + " ]";
            }
            break;
        case Banner::Kind::noProjector:
            text = s.noProjectorBanner();
            fill = Palette::live;
            break;
        case Banner::Kind::confirmPresentation:
            text = s.confirmPresentation(banner->presentation);
            break;
        }
    }
    setText(m_banner, text);
    applyStyle(m_banner, banner ? QString("background:%1; color:white;").arg(fill.name()) : QString());
}

void ControlWindow::refreshPreviews(const Texts &s)
{
    const ShowState &state = m_model->state();
    const std::vector<Cue> &cues = state.cues();
    const std::optional<int> liveIndex = state.liveIndex();
    const bool liveListed = liveIndex && *liveIndex < int(cues.size());
    // After an Open the live item may not be in the new list, so the output itself names it.
    QString liveTitle;
    std::optional<QString> liveBrief;
    if (liveListed) {
        liveTitle = s.title(cues[*liveIndex]);
        liveBrief = cues[*liveIndex].clip.brief;
    } else {
        const Base &base = state.base();
        switch (base.kind) {
        case Base::Kind::black:
            liveTitle = s.black();
            break;
        case Base::Kind::logo:
            liveTitle = s.logoCue(base.number);
            break;
        case Base::Kind::breakScreen:
            liveTitle = m_engine ? m_engine->breakTitle() : s.breakTitle();
            break;
        case Base::Kind::clip: {
            const QString file = m_engine ? m_engine->file(base.slot) : QString();
            const std::optional<Cue> found = m_model->cue(file);
            Clip clip;
            clip.file = paths::fileName(file);
            liveTitle = found ? s.title(*found) : clip.resolvedTitle();
            if (found)
                liveBrief = found->clip.brief;
            break;
        }
        }
    }
    QString live = tag(s.live(), Palette::live, Qt::white) + ' ' + liveTitle.toHtmlEscaped();
    if (state.cover()) {
        QString covered = s.covered() + " · " + s.cover(*state.cover());
        if (m_model->liveSlot())
            covered += " · " + (state.livePlaying() ? s.running() : s.paused());
        live += ' ' + tag(covered, Palette::raise, Palette::fg);
    }
    setText(m_liveLabel, live);
    setText(m_liveBrief, liveBrief.value_or(QString()));
    QString next = s.nothing();
    std::optional<QString> nextBrief;
    if (const std::optional<int> armed = state.armedIndex()) {
        next = s.title(cues[*armed]);
        nextBrief = cues[*armed].clip.brief;
        const double at = m_scrubAt.value_or(state.armedAt());
        if (state.armedSlot() && at > 0)
            next += " @ " + clockText(at);
        if (state.armedSlot() && !state.armedReady())
            next += " · " + s.loading();
        // Drawn once per armed break and language: the title and its full countdown.
        if (cues[*armed].kind == Cue::Kind::breakScreen && m_engine && m_nextBreakIndex != armed) {
            m_nextBreak = m_engine->breakPreview(cues[*armed].item);
            m_nextBreakIndex = armed;
            if (m_nextPreview)
                m_nextPreview->update();
        }
    }
    setText(m_nextLabel, tag(s.next(), Palette::armed, Qt::black) + ' ' + next.toHtmlEscaped());
    setText(m_nextBrief, nextBrief.value_or(QString()));
    if (m_nextPreview)
        m_nextPreview->update();

    const std::optional<PlayTime> armedTime = m_model->armedTime();
    const bool canScrub = state.armedSlot() && state.armedReady() && armedTime && armedTime->duration > 0;
    m_scrub->setEnabled(canScrub);
    if (!m_scrub->isSliderDown())
        m_scrub->setValue(canScrub ? qRound(1000 * state.armedAt() / armedTime->duration) : 0);

    ProgressView::Look look;
    const std::optional<PlayTime> time = m_model->liveTime();
    const std::optional<Clip> clip = m_model->liveClip();
    look.shown = m_model->liveSlot() && time;
    if (look.shown) {
        const double position = time->position;
        const double duration = std::max(time->duration, 0.001);
        const std::optional<double> planned = clip ? clip->plannedEndS : std::nullopt;
        const double tailEnd = planned && clip->tailS ? *planned + *clip->tailS : duration - 1;
        const QString toEnd = clockText(duration - position, Rounding::up);
        look.fraction = position / duration;
        if (planned)
            look.markers.push_back({*planned / duration, Qt::white});
        look.markers.push_back({tailEnd / duration, Palette::armed});
        look.position = clockText(position) + " / " + clockText(duration, Rounding::nearest);
        look.caption = planned ? s.toPlannedEnd() : s.toClipEnd();
        look.remaining = !planned               ? toEnd
                         : position <= *planned ? clockText(*planned - position, Rounding::up)
                                                : "+" + clockText(position - *planned);
        look.clipEnd = planned ? s.toClipEnd() + ' ' + toEnd : QString();
    }
    m_progress->set(look);

    std::vector<CueListView::Line> lines;
    const std::set<int> blocked = m_model->blockedCues();
    QString placeholder;
    if (!m_model->document())
        placeholder = s.noShow();
    else if (m_model->document()->rows().empty())
        placeholder = m_model->document()->concert() ? s.emptyConcert() : s.emptyMovie();
    if (m_model->document()) {
        for (const Row &row : m_model->document()->rows()) {
            if (row.kind == Row::Kind::movie) {
                lines.push_back({true, {}, QString("%1 · %2").arg(row.number + 1).arg(row.title).toUpper()});
                continue;
            }
            if (row.number < 0 || row.number >= int(cues.size()))
                continue;
            const Cue &cue = cues[row.number];
            const std::optional<double> duration =
                cue.kind == Cue::Kind::clip ? m_model->duration(cue.url) : std::nullopt;
            const int role = row.number == state.liveIndex() ? 1 : row.number == state.armedIndex() ? 2 : 0;
            lines.push_back({false, s.number(cue), s.label(cue),
                             duration ? clockText(*duration, Rounding::nearest) : QString(), role, row.number,
                             blocked.count(row.number) > 0});
        }
    }
    m_list->set(lines, placeholder);
    m_scroll->setVisible(!m_model->editor().editing());
    m_listHeader->setVisible(m_editorPanel->headerShown());
    m_open->setVisible(state.mode() == Mode::rehearsal);
    m_open->setText(s.open());
    // Only when they move, and only as far as needed, so the list never jumps while the operator scrolls.
    const std::pair<std::optional<int>, std::optional<int>> roles{state.liveIndex(), state.armedIndex()};
    if (roles != m_revealed) {
        m_revealed = roles;
        for (const std::optional<int> &index : {roles.first, roles.second}) {
            if (const std::optional<int> top = index ? m_list->top(*index) : std::nullopt)
                m_scroll->ensureVisible(0, *top + CueListView::rowHeight / 2, 0, CueListView::rowHeight);
        }
    }
}

void ControlWindow::refreshButtons(const Texts &s)
{
    const ShowState &state = m_model->state();
    const KeyMap &map = m_model->keyMap();
    m_go->set(s.go(), keyText(s, map, {Command::Kind::go}), false);
    const QStringList labels = {s.play(), s.restart(), "−30", "−5", "+5", "+30", s.black().toUpper(), s.sound()};
    for (size_t i = 0; i < m_transport.size(); ++i) {
        const auto &[button, command] = m_transport[i];
        const bool on = command.kind == Command::Kind::toggleCover && state.cover() == command.cover;
        button->set(labels[int(i)], keyText(s, map, command), on);
    }
    setText(m_picturesHeading, s.logosAndSlots().toUpper());
    for (int number = 1; number <= int(m_pictures.size()); ++number) {
        const std::optional<Picture> &picture = m_model->pictures()[number - 1];
        PictureButton::Look look;
        look.key = keyText(s, map, Command::toggleCover(Cover::logo(number)));
        look.on = state.cover() == Cover::logo(number);
        look.filled = picture.has_value();
        look.selected = m_model->editor().selectedPicture() == number;
        if (!picture) {
            look.name = m_model->editor().editing() ? s.addPicture() : s.emptySlot();
            m_pictures[number - 1]->set(look);
            continue;
        }
        look.name = s.picture(number);
        look.own = picture->source == PictureSource::concert;
        look.tag = look.own ? s.concertTag() : s.defaultTag();
        look.broken = !m_model->showablePictures().count(number);
        if (picture->file.kind == LogoFile::Kind::loop) {
            look.loop = s.loopTag();
        } else {
            const QString url = picture->file.url;
            if (!m_thumbnails.count(url)) {
                QImageReader reader(paths::existing(url));
                reader.setAutoTransform(true);
                reader.setScaledSize(reader.size().scaled(160, 68, Qt::KeepAspectRatio));
                m_thumbnails[url] = QPixmap::fromImage(reader.read());
            }
            look.thumbnail = m_thumbnails[url];
        }
        m_pictures[number - 1]->set(look);
    }
}

void ControlWindow::refreshStatus(const Texts &s)
{
    QStringList parts;
    for (const StatusPart &part : m_model->status()) {
        const QColor colour = part.tone == StatusPart::Tone::ok      ? Palette::ok
                              : part.tone == StatusPart::Tone::error ? Palette::live
                              : part.tone == StatusPart::Tone::dim   ? Palette::dim
                                                                     : Palette::warn;
        parts << html(part.text, colour);
    }
    setText(m_status, parts.join(html("  ·  ", Palette::dim)));
    refreshChips(s);
}

// Plain buttons, not a menu: an open menu would take Enter and the arrows from the show.
void ControlWindow::refreshChips(const Texts &s)
{
    const std::vector<DisplayChoice> &displays = m_model->displays();
    const bool locked = m_model->state().mode() == Mode::concert;
    QStringList signature{s.output(),
                          s.automatic(),
                          QString::number(m_model->automaticOutput()),
                          QString::number(m_model->outputDisplay().value_or(0)),
                          QString::number(locked),
                          s.view(),
                          QString::number(int(m_model->presentation()))};
    for (const DisplayChoice &choice : displays)
        signature << QString::number(choice.id) << choice.name;
    if (signature.join('\n') == m_chipsShown)
        return;
    m_chipsShown = signature.join('\n');
    while (QLayoutItem *item = m_chips->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    auto *label = new QLabel(s.output() + ':', this);
    applyStyle(label, QString("color:%1;").arg(Palette::dim.name()));
    m_chips->addWidget(label);
    const auto add = [&](const QString &text, bool on, const OutputChoice &choice) {
        QPushButton *button = chip(text, this);
        styleChip(button, on);
        // A display's name comes from its maker, so it may be any length.
        QFont font = button->font();
        font.setWeight(QFont::DemiBold);
        const QString shown = QFontMetrics(font).elidedText(text, Qt::ElideRight, chipTextWidth);
        if (shown != text) {
            button->setText(shown);
            button->setToolTip(text);
        }
        button->setEnabled(!locked);
        connect(button, &QPushButton::clicked, this, [this, choice] { m_model->pickOutput(choice); });
        m_chips->addWidget(button);
    };
    add(s.automatic(), m_model->automaticOutput(), OutputChoice{});
    if (displays.empty()) {
        auto *none = new QLabel(s.noExternalDisplay(), this);
        applyStyle(none, QString("color:%1;").arg(Palette::dim.name()));
        m_chips->addWidget(none);
    }
    for (const DisplayChoice &choice : displays)
        add(s.display(choice.name, choice.id), m_model->outputDisplay() == choice.id, OutputChoice{choice.id});
    // Hidden, not just disabled, in concert: the output is always fullscreen there.
    if (locked)
        return;
    m_chips->addSpacing(16);
    auto *view = new QLabel(s.view() + ':', this);
    applyStyle(view, QString("color:%1;").arg(Palette::dim.name()));
    m_chips->addWidget(view);
    for (const OutputPresentation presentation :
         {OutputPresentation::fullscreen, OutputPresentation::window, OutputPresentation::off}) {
        QPushButton *button = chip(s.presentation(presentation), this);
        styleChip(button, m_model->presentation() == presentation);
        connect(button, &QPushButton::clicked, this, [this, presentation] { m_model->pickPresentation(presentation); });
        m_chips->addWidget(button);
    }
}
