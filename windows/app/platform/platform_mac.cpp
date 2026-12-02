#include "platform.h"

#include "appinfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QKeyEvent>
#include <QLockFile>
#include <QScreen>
#include <QStandardPaths>
#include <QWindow>
#include <csignal>
#include <memory>
#include <signal.h>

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

QString keyCharacter(quint32)
{
    return {};
}

bool altGr()
{
    return false;
}

void guardSystemMenu() {}

// Not the Mac app's folder, which is named by its bundle ID.
QString settingsFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + '/' + AppInfo::name;
}

// A lock file stands in for the named mutex; a dead holder's lock counts as free.
bool claimInstance(const QString &name)
{
    static std::unique_ptr<QLockFile> held;
    auto lock = std::make_unique<QLockFile>(QDir::temp().filePath(name + ".lock"));
    if (!lock->tryLock(0))
        return false;
    held = std::move(lock);
    return true;
}

bool raiseRunningInstance(QString *)
{
    return true;
}

void markControlWindow(QWindow *, const QString &) {}

void logControlEvent(void *) {}

bool isBuiltIn(QScreen *screen)
{
    return screen->name().contains("Built-in", Qt::CaseInsensitive);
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

QString logsFolder()
{
    return settingsFolder() + "/Logs";
}

// A reader that closes early must not kill the run, as in the Mac app's --check and --mcp.
void consoleOutput()
{
    std::signal(SIGPIPE, SIG_IGN);
}

// The lock file of claimInstance, read without taking it, so a starting app never finds it held.
std::optional<bool> instanceRunning(const QString &name)
{
    QLockFile lock(QDir::temp().filePath(name + ".lock"));
    qint64 pid = 0;
    if (!lock.getLockInfo(&pid, nullptr, nullptr))
        return false;
    return pid > 0 && ::kill(pid_t(pid), 0) == 0;
}

DisplayModes displayModes(QScreen *screen)
{
    return {screen ? screen->refreshRate() : 0, {}};
}

bool onBattery()
{
    return false;
}

bool audioToDisplay()
{
    return false;
}

bool clonedDisplay()
{
    return false;
}

void watchSystem(const std::function<void()> &) {}

void allowOutputMoves(bool) {}

std::optional<quint64> memory()
{
    return std::nullopt;
}

bool reveal(const QString &)
{
    return false;
}

QString tarProgram()
{
    return "/usr/bin/tar";
}
} // namespace Platform
