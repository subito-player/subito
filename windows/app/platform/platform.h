#pragma once

#include <QSize>
#include <QString>
#include <QStringList>

class QKeyEvent;
class QScreen;
class QWindow;

// Every Win32 call lives in platform_win.cpp; platform_mac.cpp is the stub for the native test build.
namespace Platform {
struct OutputStyle
{
    // WS_BORDER, so drivers do not treat the GL window as exclusive fullscreen (QTBUG-47247).
    bool border = false;
    // One pixel short of the screen, for the same reason.
    bool inset = false;
};

// Crash line, display and system kept awake.
void startProcess();
QString exeFolder();

// Covers the screen in real pixels; logs a correction when Windows places it elsewhere.
void placeOutput(QWindow *output, QScreen *screen, const OutputStyle &style);
// Blocks every move or resize of the output that placeOutput did not make.
bool outputEvent(QWindow *output, void *message, qintptr *result);
int blockedMoves();
// Classes of the visible windows above and overlapping the output; raises it back to the top when any.
QStringList keepOnTop(QWindow *output);
void setBorder(QWindow *output, bool border);
QSize clientPixels(QWindow *window);
// Window, client and monitor rectangles and DPI, for the log.
QString outputRects(QWindow *output);

void clipCursor(QScreen *control);
void releaseCursor();
QString cursorClip();

// Scan code, virtual key, extended flag and NumLock, for the log.
QString keyDetails(const QKeyEvent *event);
QString refreshRates(QScreen *screen);
QString power();
QString audioDevice();
} // namespace Platform
