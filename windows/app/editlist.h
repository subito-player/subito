#pragma once

#include "showdocument.h"

#include <QObject>
#include <QPoint>
#include <QStringList>
#include <QWidget>
#include <optional>
#include <vector>

class AppModel;
class QMimeData;
struct Texts;

// The edit-mode cue list; rows move by its own mouse tracking, as a system drag's loop would hold the show keys.
class EditList : public QWidget
{
public:
    static constexpr int rowHeight = 34;
    static constexpr int controlWidth = 40;

    EditList(AppModel *model, QWidget *parent);

    void refresh(const Texts &s);
    // The y of the cue's row, for scrolling it into view.
    std::optional<int> top(int cue) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct Line
    {
        bool header = false;
        QString number;
        QString label;
        QString meta;
        // 0 none, 1 live, 2 armed.
        int role = 0;
        int cue = -1;
        // Index into the document's rows.
        int row = -1;
        std::optional<Place> place;
        bool locked = false;
        bool selected = false;
        bool pending = false;
        // Preflight says it cannot play: a red dot after the label, as in the show list.
        bool blocked = false;

        bool operator==(const Line &other) const
        {
            return header == other.header && number == other.number && label == other.label && meta == other.meta &&
                   role == other.role && cue == other.cue && row == other.row && place == other.place &&
                   locked == other.locked && selected == other.selected && pending == other.pending &&
                   blocked == other.blocked;
        }
    };

    int firstTop() const;
    std::optional<int> lineAt(qreal y) const;
    std::optional<Row> documentRow(int line) const;
    bool acceptsDrop(const QMimeData *data, qreal y) const;

    AppModel *m_model;
    std::vector<Line> m_lines;
    QString m_placeholder;
    std::optional<int> m_pressed;
    QPoint m_pressAt;
    // Set while a row is being dragged; the model's token for it.
    QString m_token;
    std::optional<int> m_target;
};

// Explorer files dropped on the playing list start editing where the Mac app does (DropKind, EditMode::dropFiles).
class DropTarget : public QObject
{
public:
    // Takes drops on `widget` (the list's viewport) and leaves every other event alone.
    DropTarget(AppModel *model, QWidget *widget);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    AppModel *m_model;
};

namespace Drops {
// The dropped items that are local files, in the core's '/' form.
QStringList files(const QMimeData *data);
} // namespace Drops
