#pragma once

#include <QSize>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include <vector>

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
// The character the key types with no modifier, on any keyboard layout; empty for none.
QString keyCharacter(quint32 virtualKey);
// AltGr is down (Windows sends it as left Ctrl plus right Alt); it never matches a chord.
bool altGr();
// Alt+Space, Alt alone and F10 never open the system menu, a modal menu that would take Enter.
void guardSystemMenu();

// %APPDATA%\Subito: settings.json, keymap.json, slots.json.
QString settingsFolder();
// A named mutex held for the process's life; false when another instance holds it.
bool claimInstance(const QString &name);
// Brings the running instance's control window to the front; it may still be starting, so this waits up to 2 s.
bool raiseRunningInstance(QString *stateBefore);
// So a second launch can find the control window, and logout and shutdown wait with a reason Windows shows.
void markControlWindow(QWindow *window, const QString &shutdownReason);
// WM_DPICHANGED and WM_DISPLAYCHANGE on the control window, for the log.
void logControlEvent(void *message);
// A laptop's own panel (QueryDisplayConfig).
bool isBuiltIn(QScreen *screen);
QString refreshRates(QScreen *screen);
QString power();
QString audioDevice();

// --- Preflight, logs and the headless modes (W4) ---
struct DisplayModes
{
    // 0 when unknown.
    double current = 0;
    // Rates at the current resolution, as Windows settings offers them.
    std::vector<double> available;
};

// %LOCALAPPDATA%\Subito\Logs.
QString logsFolder();
// --check and --mcp: a GUI exe has no console, so it borrows its parent's when started from one; LF, never CRLF.
void consoleOutput();
// The instance mutex exists; nullopt when Windows cannot tell.
std::optional<bool> instanceRunning(const QString &name);
DisplayModes displayModes(QScreen *screen);
bool onBattery();
// The default sound device is a display (HDMI or DisplayPort).
bool audioToDisplay();
// Windows "Duplicate": two displays on one source, which Qt sees as a single screen.
bool clonedDisplay();
// Power source and default sound device changes, delivered on the GUI thread.
void watchSystem(const std::function<void()> &onChange);
// The Window and Off output views: the output may move then.
void allowOutputMoves(bool allow);

// --- Advanced view (W6) ---
// This process's working set in bytes; nullopt when Windows cannot tell.
std::optional<quint64> memory();
// Explorer on the file's folder with the file selected.
bool reveal(const QString &path);
// bsdtar, which writes a zip with -a: Windows' own tar.exe (since Windows 10 1803), /usr/bin/tar on the Mac.
QString tarProgram();
} // namespace Platform
