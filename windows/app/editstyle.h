#pragma once

#include <QColor>
#include <QFont>
#include <QPushButton>
#include <QString>

// The editor's look: ControlWindow's palette and its bar buttons, kept here so the editor files stand alone.
namespace EditStyle {
inline const QColor panel(0x17, 0x18, 0x1D);
inline const QColor raise(0x20, 0x22, 0x2A);
inline const QColor line(0x30, 0x33, 0x3D);
inline const QColor fg(0xE3, 0xE5, 0xEA);
inline const QColor dim(0x8B, 0x90, 0xA0);
inline const QColor live(0xFF, 0x3B, 0x30);
inline const QColor liveBg(0x4D, 0x15, 0x13);
inline const QColor armed(0xFF, 0xB0, 0x20);
inline const QColor armedBg(0x45, 0x36, 0x0C);
inline const QColor confirm(0x2D, 0x5F, 0xD8);

inline QFont font(int pixels, int weight = QFont::Normal)
{
    QFont result;
    result.setPixelSize(pixels);
    result.setWeight(QFont::Weight(weight));
    return result;
}

// Blue while on or pending, as the Mac's BarButton.
inline void style(QPushButton *button, bool on)
{
    const QString style = QString("QPushButton { background:%1; color:%2; border:1px solid %3; border-radius:5px; "
                                  "padding:3px 10px; font-weight:600; } QPushButton:disabled { color:%4; }")
                              .arg(on ? confirm.name() : raise.name(), on ? "white" : fg.name(),
                                   on ? confirm.name() : line.name(), dim.name());
    if (button->styleSheet() != style)
        button->setStyleSheet(style);
}

// Never focusable, so Enter, Space and the arrows keep reaching the show.
inline QPushButton *button(QWidget *parent)
{
    auto *result = new QPushButton(parent);
    result->setFocusPolicy(Qt::NoFocus);
    result->setCursor(Qt::PointingHandCursor);
    style(result, false);
    return result;
}
} // namespace EditStyle
