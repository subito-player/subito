#include "platform.h"

#include <QCoreApplication>
#include <QDir>
#include <QKeyEvent>
#include <QScreen>
#include <QWindow>

// Note: the native Mac build only runs tests; none of this reaches a screen.
namespace Platform {
void startProcess() {}

QString exeFolder()
{
    return QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QDir::currentPath();
}

void placeOutput(QWindow *output, QScreen *screen, const OutputStyle &)
{
    output->setScreen(screen);
    output->setGeometry(screen->geometry());
    output->show();
}

bool outputEvent(QWindow *, void *, qintptr *)
{
    return false;
}

int blockedMoves()
{
    return 0;
}

QStringList keepOnTop(QWindow *)
{
    return {};
}

void setBorder(QWindow *, bool) {}

QSize clientPixels(QWindow *window)
{
    return window->size() * window->devicePixelRatio();
}

QString outputRects(QWindow *output)
{
    const QRect frame = output->geometry();
    return QString("window %1,%2 %3x%4 (Qt)").arg(frame.x()).arg(frame.y()).arg(frame.width()).arg(frame.height());
}

void clipCursor(QScreen *) {}

void releaseCursor() {}

QString cursorClip()
{
    return "n/a";
}

QString keyDetails(const QKeyEvent *event)
{
    return QString("scan 0x%1 vk 0x%2").arg(event->nativeScanCode(), 0, 16).arg(event->nativeVirtualKey(), 0, 16);
}

QString refreshRates(QScreen *screen)
{
    return QString("%1 Hz").arg(screen->refreshRate(), 0, 'f', 2);
}

QString power()
{
    return "n/a";
}

QString audioDevice()
{
    return "n/a";
}
} // namespace Platform
