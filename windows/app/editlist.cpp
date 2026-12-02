#include "editlist.h"

#include "appmodel.h"
#include "dropkind.h"
#include "editstyle.h"
#include "log.h"
#include "paths.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace {
const int listTop = 6;
const int placeholderHeight = 60;

void paintLock(QPainter &painter, const QRectF &box)
{
    const QPointF centre = box.center();
    painter.setPen(QPen(EditStyle::live, 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawArc(QRectF(centre.x() - 4, centre.y() - 8, 8, 10), 0, 180 * 16);
    painter.setPen(Qt::NoPen);
    painter.setBrush(EditStyle::live);
    painter.drawRoundedRect(QRectF(centre.x() - 6, centre.y() - 2, 12, 9), 2, 2);
}

void paintTrash(QPainter &painter, const QRectF &box, const QColor &ink)
{
    const QPointF centre = box.center();
    painter.setPen(QPen(ink, 1.6));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(centre.x() - 6, centre.y() - 5), QPointF(centre.x() + 6, centre.y() - 5));
    painter.drawLine(QPointF(centre.x() - 2, centre.y() - 7), QPointF(centre.x() + 2, centre.y() - 7));
    QPainterPath can;
    can.moveTo(centre.x() - 5, centre.y() - 3);
    can.lineTo(centre.x() - 4, centre.y() + 7);
    can.lineTo(centre.x() + 4, centre.y() + 7);
    can.lineTo(centre.x() + 5, centre.y() - 3);
    painter.drawPath(can);
    painter.drawLine(QPointF(centre.x() - 1.5, centre.y() - 1), QPointF(centre.x() - 1.5, centre.y() + 5));
    painter.drawLine(QPointF(centre.x() + 1.5, centre.y() - 1), QPointF(centre.x() + 1.5, centre.y() + 5));
}
} // namespace

EditList::EditList(AppModel *model, QWidget *parent) : QWidget(parent), m_model(model)
{
    setFocusPolicy(Qt::NoFocus);
    setAcceptDrops(true);
}

void EditList::refresh(const Texts &s)
{
    const EditMode &editor = m_model->editor();
    const ShowState &state = m_model->state();
    const std::vector<Cue> &cues = state.cues();
    const std::set<int> blocked = m_model->blockedCues();
    std::vector<Line> lines;
    QString placeholder;
    if (m_model->document() && m_model->document()->rows().empty())
        placeholder = m_model->document()->concert() ? s.emptyConcert() : s.emptyMovie();
    if (m_model->document()) {
        const std::vector<Row> &rows = m_model->document()->rows();
        for (int index = 0; index < int(rows.size()); ++index) {
            const Row &row = rows[index];
            Line line;
            line.row = index;
            line.place = row.place;
            if (row.place) {
                line.locked = editor.isLocked(*row.place);
                line.selected = editor.selection() == row.place;
                line.pending = editor.deletePending() == row.place;
            }
            if (row.kind == Row::Kind::movie) {
                line.header = true;
                line.label = QString("%1 · %2").arg(row.number + 1).arg(row.title).toUpper();
                lines.push_back(line);
                continue;
            }
            if (row.number < 0 || row.number >= int(cues.size()))
                continue;
            const Cue &cue = cues[row.number];
            const std::optional<double> duration =
                cue.kind == Cue::Kind::clip ? m_model->duration(cue.url) : std::nullopt;
            line.number = s.number(cue);
            line.label = s.label(cue);
            line.meta = duration ? clockText(*duration, Rounding::nearest) : QString();
            line.role = row.number == state.liveIndex() ? 1 : row.number == state.armedIndex() ? 2 : 0;
            line.cue = row.number;
            line.blocked = blocked.count(row.number) > 0;
            lines.push_back(line);
        }
    }
    if (lines == m_lines && placeholder == m_placeholder)
        return;
    m_lines = lines;
    m_placeholder = placeholder;
    setMinimumHeight(firstTop() + int(m_lines.size()) * rowHeight + listTop);
    update();
}

std::optional<int> EditList::top(int cue) const
{
    for (int index = 0; index < int(m_lines.size()); ++index) {
        if (!m_lines[index].header && m_lines[index].cue == cue)
            return firstTop() + index * rowHeight;
    }
    return std::nullopt;
}

int EditList::firstTop() const
{
    return listTop + (m_placeholder.isEmpty() ? 0 : placeholderHeight);
}

std::optional<int> EditList::lineAt(qreal y) const
{
    const int index = int(std::floor((y - firstTop()) / rowHeight));
    return y >= firstTop() && index < int(m_lines.size()) ? std::optional(index) : std::nullopt;
}

std::optional<Row> EditList::documentRow(int line) const
{
    if (!m_model->document() || line < 0 || line >= int(m_lines.size()))
        return std::nullopt;
    const std::vector<Row> &rows = m_model->document()->rows();
    const int row = m_lines[line].row;
    return row >= 0 && row < int(rows.size()) ? std::optional(rows[row]) : std::nullopt;
}

void EditList::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (!m_placeholder.isEmpty()) {
        painter.setPen(EditStyle::dim);
        painter.setFont(EditStyle::font(15));
        painter.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                         m_placeholder);
    }
    int y = firstTop();
    for (int index = 0; index < int(m_lines.size()); ++index) {
        const Line &line = m_lines[index];
        const QRect row(0, y, width(), rowHeight);
        const int right = width() - (line.place ? controlWidth : 0);
        if (line.header) {
            QFont heading = EditStyle::font(13, QFont::DemiBold);
            heading.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
            painter.setFont(heading);
            painter.setPen(EditStyle::dim);
            painter.drawText(QRect(14, y + 14, right - 28, rowHeight - 18), Qt::AlignLeft | Qt::AlignVCenter,
                             QFontMetrics(heading).elidedText(line.label, Qt::ElideRight, right - 28));
        } else {
            if (line.role) {
                painter.fillRect(row, line.role == 1 ? EditStyle::liveBg : EditStyle::armedBg);
                painter.fillRect(QRect(0, y, 4, rowHeight), line.role == 1 ? EditStyle::live : EditStyle::armed);
            }
            const QFont number = EditStyle::font(15, QFont::DemiBold);
            const QFont meta = EditStyle::font(14);
            const int metaWidth = QFontMetrics(meta).horizontalAdvance(line.meta);
            const int numberWidth = std::max(24, QFontMetrics(number).horizontalAdvance(line.number));
            painter.setFont(number);
            painter.setPen(EditStyle::dim);
            painter.drawText(QRect(16, y, numberWidth, rowHeight), Qt::AlignLeft | Qt::AlignVCenter, line.number);
            const int left = 16 + numberWidth + 10;
            const int labelRight = right - 8 - metaWidth - 8 - (line.blocked ? 18 : 0);
            painter.setFont(EditStyle::font(17));
            painter.setPen(EditStyle::fg);
            const QString label = painter.fontMetrics().elidedText(line.label, Qt::ElideRight, labelRight - left);
            painter.drawText(QRect(left, y, labelRight - left, rowHeight), Qt::AlignLeft | Qt::AlignVCenter, label);
            if (line.blocked) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(EditStyle::live);
                const int dotX = left + painter.fontMetrics().horizontalAdvance(label) + 8;
                painter.drawEllipse(QRect(dotX, y + rowHeight / 2 - 5, 10, 10));
            }
            painter.setFont(meta);
            painter.setPen(EditStyle::dim);
            painter.drawText(QRect(labelRight + 8, y, metaWidth, rowHeight), Qt::AlignRight | Qt::AlignVCenter,
                             line.meta);
        }
        if (line.place) {
            const QRectF control(right, y, controlWidth, rowHeight);
            if (line.locked) {
                paintLock(painter, control);
            } else {
                if (line.pending) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(EditStyle::confirm);
                    painter.drawRoundedRect(control.adjusted(6, 4, -6, -4), 5, 5);
                }
                paintTrash(painter, control, line.pending ? QColor(Qt::white) : EditStyle::dim);
            }
        }
        if (line.selected || (!m_token.isEmpty() && m_target == index)) {
            QPen pen(EditStyle::confirm, 2);
            if (!line.selected)
                pen.setDashPattern({3, 2});
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(row).adjusted(1, 1, -1, -1), 3, 3);
        }
        y += rowHeight;
    }
}

void EditList::mousePressEvent(QMouseEvent *event)
{
    m_pressed = event->button() == Qt::LeftButton ? lineAt(event->position().y()) : std::nullopt;
    m_pressAt = event->position().toPoint();
}

void EditList::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_pressed || *m_pressed >= int(m_lines.size()) || !(event->buttons() & Qt::LeftButton))
        return;
    const Line &line = m_lines[*m_pressed];
    // The live row stays put: no drag starts from it.
    if (m_token.isEmpty()) {
        if (!line.place || line.locked ||
            (event->position().toPoint() - m_pressAt).manhattanLength() < QApplication::startDragDistance())
            return;
        m_token = m_model->editor().startDrag(*line.place);
        setCursor(Qt::ClosedHandCursor);
    }
    const std::optional<int> target = lineAt(event->position().y());
    if (target != m_target) {
        m_target = target;
        update();
    }
}

void EditList::mouseReleaseEvent(QMouseEvent *event)
{
    const std::optional<int> pressed = m_pressed;
    const QString token = m_token;
    const std::optional<int> released = lineAt(event->position().y());
    m_pressed.reset();
    m_token.clear();
    m_target.reset();
    unsetCursor();
    update();
    if (!pressed || event->button() != Qt::LeftButton)
        return;
    if (!token.isEmpty()) {
        const std::optional<Row> row = released ? documentRow(*released) : std::nullopt;
        if (row)
            m_model->editor().drop(token, *row);
        else
            logLine("drop ignored: outside the list");
        return;
    }
    if (released != pressed || *pressed >= int(m_lines.size()))
        return;
    const Line &line = m_lines[*pressed];
    if (!line.place)
        return;
    if (!line.locked && event->position().x() >= width() - controlWidth)
        m_model->editor().requestDelete(*line.place);
    else
        m_model->editor().select(line.place);
}

bool EditList::acceptsDrop(const QMimeData *data, qreal y) const
{
    switch (classifyDrop({data->formats()})) {
    case DropKind::files:
        return m_model->editor().canDropFiles();
    case DropKind::row:
        return m_model->editor().editing() && lineAt(y);
    case DropKind::none:
        break;
    }
    return false;
}

void EditList::dragEnterEvent(QDragEnterEvent *event)
{
    if (acceptsDrop(event->mimeData(), event->position().y()))
        event->acceptProposedAction();
}

void EditList::dragMoveEvent(QDragMoveEvent *event)
{
    if (acceptsDrop(event->mimeData(), event->position().y()))
        event->acceptProposedAction();
    else
        event->ignore();
}

// Text from another app reads as a row, whose token never matches, so the model ignores it.
void EditList::dropEvent(QDropEvent *event)
{
    const QMimeData *data = event->mimeData();
    if (!acceptsDrop(data, event->position().y()))
        return;
    event->acceptProposedAction();
    const std::optional<int> line = lineAt(event->position().y());
    logLine(QString("drop on row %1").arg(line ? QString::number(*line) : QStringLiteral("list")));
    if (classifyDrop({data->formats()}) == DropKind::files) {
        m_model->editor().dropFiles(Drops::files(data));
        return;
    }
    if (const std::optional<Row> row = line ? documentRow(*line) : std::nullopt)
        m_model->editor().drop(data->text(), *row);
}

DropTarget::DropTarget(AppModel *model, QWidget *widget) : QObject(widget), m_model(model)
{
    widget->setAcceptDrops(true);
    widget->installEventFilter(this);
}

bool DropTarget::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *drag = static_cast<QDragMoveEvent *>(event);
        if (classifyDrop({drag->mimeData()->formats()}) == DropKind::files && m_model->editor().canDropFiles())
            drag->acceptProposedAction();
        else
            drag->ignore();
        return true;
    }
    case QEvent::Drop: {
        auto *drop = static_cast<QDropEvent *>(event);
        if (classifyDrop({drop->mimeData()->formats()}) != DropKind::files)
            return true;
        logLine("drop on the list");
        if (m_model->editor().dropFiles(Drops::files(drop->mimeData())))
            drop->acceptProposedAction();
        return true;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

namespace Drops {
QStringList files(const QMimeData *data)
{
    QStringList result;
    for (const QUrl &url : data->urls()) {
        if (url.isLocalFile())
            result.append(paths::internal(url.toLocalFile()));
    }
    return result;
}
} // namespace Drops
