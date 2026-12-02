#include "platform.h"

#include "../log.h"
#include "appinfo.h"

#include <QAbstractNativeEventFilter>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QScreen>
#include <QStandardPaths>
#include <QWindow>
#include <QtGui/qscreen_platform.h>
#include <dwmapi.h>
#include <mmdeviceapi.h>
#include <set>
#include <string>
#include <vector>
#include <windows.h>

namespace {
QWindow *placing = nullptr;
int blocked = 0;

HANDLE instance = nullptr;

// Set on the control window, so a second launch finds it among every window of the session.
std::wstring controlProperty()
{
    return (QString(AppInfo::name) + ".control").toStdWString();
}

// Qt opens the system menu on Alt+Space itself, and Windows on Alt or F10 alone: a modal that would take Enter.
class SystemMenuGuard : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray &, void *message, qintptr *result) override
    {
        const auto *msg = static_cast<MSG *>(message);
        if (msg->message == WM_SYSCOMMAND && (msg->wParam & 0xFFF0) == SC_KEYMENU) {
            *result = 0;
            return true;
        }
        if (msg->message != WM_SYSKEYDOWN || msg->wParam != VK_SPACE)
            return false;
        // The press still counts, as Alt+Space: a stray Alt reaches Space.
        if (QWindow *window = QGuiApplication::focusWindow()) {
            Qt::KeyboardModifiers modifiers = Qt::AltModifier;
            if (GetKeyState(VK_SHIFT) & 0x8000)
                modifiers |= Qt::ShiftModifier;
            if (GetKeyState(VK_CONTROL) & 0x8000)
                modifiers |= Qt::ControlModifier;
            QKeyEvent event(QEvent::KeyPress, Qt::Key_Space, modifiers, quint32(msg->lParam >> 16) & 0x1ff, VK_SPACE, 0,
                            " ", (msg->lParam >> 30) & 1);
            QGuiApplication::sendEvent(window, &event);
        }
        *result = 0;
        return true;
    }
};

// PKEY_Device_FriendlyName, spelled out so no GUID library is needed.
const PROPERTYKEY friendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

// Like QWidget::internalWinId: null until the window exists, never creating it (winId() inside CreateWindowEx nests).
HWND existing(QWindow *window)
{
    return window->handle() ? reinterpret_cast<HWND>(window->winId()) : nullptr;
}

QString text(const RECT &rect)
{
    return QString("%1,%2 %3x%4").arg(rect.left).arg(rect.top).arg(rect.right - rect.left).arg(rect.bottom - rect.top);
}

bool monitorInfo(QScreen *screen, MONITORINFOEXW *info)
{
    auto *native = screen ? screen->nativeInterface<QNativeInterface::QWindowsScreen>() : nullptr;
    info->cbSize = sizeof *info;
    return native && native->handle() && GetMonitorInfoW(native->handle(), info);
}

void applyBorder(HWND hwnd, bool border)
{
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const LONG_PTR wanted = border ? style | WS_BORDER : style & ~static_cast<LONG_PTR>(WS_BORDER);
    if (wanted == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    logLine(border ? "output: border on" : "output: border off");
}

// The reason for a crash, written before Windows ends the process.
LONG WINAPI logCrash(EXCEPTION_POINTERS *info)
{
    // The pointer must not stay locked to the laptop once the app is gone.
    ClipCursor(nullptr);
    const auto *record = info->ExceptionRecord;
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(record->ExceptionAddress), &module))
        GetModuleFileNameW(module, name, MAX_PATH);
    const auto offset = reinterpret_cast<quintptr>(record->ExceptionAddress) - reinterpret_cast<quintptr>(module);
    logLine(QString("CRASH: exception 0x%1 in %2 at offset 0x%3")
                .arg(static_cast<quint32>(record->ExceptionCode), 8, 16, QChar('0'))
                .arg(QString::fromWCharArray(name))
                .arg(offset, 0, 16));
    return EXCEPTION_CONTINUE_SEARCH;
}
} // namespace

namespace Platform {
void startProcess()
{
    SetUnhandledExceptionFilter(logCrash);
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    // A clip smaller than the virtual screen here was left by a run that was killed (drill: forced stop).
    const RECT screen = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                         GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                         GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    logLine("cursor at start: clip " + cursorClip() + ", virtual screen " + text(screen));
}

QString exeFolder()
{
    wchar_t path[4096] = {};
    const DWORD length = GetModuleFileNameW(nullptr, path, 4096);
    return QFileInfo(QDir::fromNativeSeparators(QString::fromWCharArray(path, length))).absolutePath();
}

void placeOutput(QWindow *output, QScreen *screen, const OutputStyle &style)
{
    MONITORINFOEXW info{};
    if (!monitorInfo(screen, &info)) {
        logLine("output: no monitor for " + screen->name() + ", not placed");
        return;
    }
    RECT target = info.rcMonitor;
    if (style.inset)
        target.bottom -= 1;
    placing = output;
    output->setScreen(screen);
    output->setGeometry(screen->geometry());
    output->create();
    const HWND hwnd = existing(output);
    if (!hwnd) {
        placing = nullptr;
        logLine("output: the window could not be created, not placed");
        return;
    }
    applyBorder(hwnd, style.border);
    // Mixed scaling: Qt answers WM_DPICHANGED with its own rectangle, so the real pixels are set until they hold.
    for (int attempt = 1; attempt <= 3; ++attempt) {
        SetWindowPos(hwnd, HWND_TOPMOST, target.left, target.top, target.right - target.left,
                     target.bottom - target.top, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        if (attempt == 1)
            output->show();
        RECT actual;
        GetWindowRect(hwnd, &actual);
        if (EqualRect(&actual, &target))
            break;
        logLine(QString("output: correction %1, Windows has it at %2 instead of %3")
                    .arg(attempt)
                    .arg(text(actual), text(target)));
    }
    placing = nullptr;
    logLine("output: placed on " + screen->name() + ": " + outputRects(output));
}

bool outputEvent(QWindow *output, void *message, qintptr *)
{
    const auto *msg = static_cast<MSG *>(message);
    // Windows re-homes windows of a removed display onto the laptop panel: only placeOutput may move this one.
    if (msg->message == WM_WINDOWPOSCHANGING && placing != output) {
        auto *pos = reinterpret_cast<WINDOWPOS *>(msg->lParam);
        RECT now;
        GetWindowRect(msg->hwnd, &now);
        const bool moves = !(pos->flags & SWP_NOMOVE) && (pos->x != now.left || pos->y != now.top);
        const bool sizes =
            !(pos->flags & SWP_NOSIZE) && (pos->cx != now.right - now.left || pos->cy != now.bottom - now.top);
        if (moves || sizes) {
            pos->flags |= SWP_NOMOVE | SWP_NOSIZE;
            ++blocked;
            logLine(QString("output: blocked a move to %1,%2 size %3x%4")
                        .arg(pos->x)
                        .arg(pos->y)
                        .arg(pos->cx)
                        .arg(pos->cy));
        }
    } else if (msg->message == WM_DPICHANGED) {
        logLine(QString("output: WM_DPICHANGED to %1 dpi").arg(LOWORD(msg->wParam)));
    } else if (msg->message == WM_DISPLAYCHANGE) {
        logLine(QString("output: WM_DISPLAYCHANGE %1x%2").arg(LOWORD(msg->lParam)).arg(HIWORD(msg->lParam)));
    }
    return false;
}

int blockedMoves()
{
    return blocked;
}

QStringList keepOnTop(QWindow *output)
{
    const HWND self = existing(output);
    if (!output->isVisible() || !self)
        return {};
    RECT mine;
    GetWindowRect(self, &mine);
    QStringList above;
    int steps = 0;
    for (HWND other = GetWindow(self, GW_HWNDPREV); other && steps < 500;
         other = GetWindow(other, GW_HWNDPREV), ++steps) {
        RECT rect;
        RECT overlap;
        BOOL cloaked = FALSE;
        DwmGetWindowAttribute(other, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        if (!IsWindowVisible(other) || cloaked || !GetWindowRect(other, &rect) ||
            !IntersectRect(&overlap, &rect, &mine))
            continue;
        wchar_t name[80] = {};
        GetClassNameW(other, name, 80);
        above << QString::fromWCharArray(name);
    }
    if (!above.isEmpty())
        SetWindowPos(self, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    return above;
}

void setBorder(QWindow *output, bool border)
{
    if (output->handle())
        applyBorder(existing(output), border);
}

QSize clientPixels(QWindow *window)
{
    RECT client;
    if (!window->handle() || !GetClientRect(existing(window), &client))
        return window->size() * window->devicePixelRatio();
    return QSize(client.right - client.left, client.bottom - client.top);
}

QString outputRects(QWindow *output)
{
    if (!output->handle())
        return "not created";
    const HWND hwnd = existing(output);
    RECT window;
    RECT client;
    GetWindowRect(hwnd, &window);
    GetClientRect(hwnd, &client);
    POINT origin = {0, 0};
    ClientToScreen(hwnd, &origin);
    OffsetRect(&client, origin.x, origin.y);
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const QRect qt = output->geometry();
    return QString("window %1, client %2, monitor %3 (%4), %5 dpi; Qt %6,%7 %8x%9 at %10x")
        .arg(text(window), text(client), text(info.rcMonitor), QString::fromWCharArray(info.szDevice))
        .arg(GetDpiForWindow(hwnd))
        .arg(qt.x())
        .arg(qt.y())
        .arg(qt.width())
        .arg(qt.height())
        .arg(output->devicePixelRatio());
}

void clipCursor(QScreen *control)
{
    MONITORINFOEXW info{};
    if (!monitorInfo(control, &info))
        return;
    RECT current;
    // Other programs and Windows itself drop the clip, so it is checked and set again on every tick.
    if (GetClipCursor(&current) && EqualRect(&current, &info.rcMonitor))
        return;
    ClipCursor(&info.rcMonitor);
    logLine("cursor: kept on " + text(info.rcMonitor));
}

void releaseCursor()
{
    ClipCursor(nullptr);
}

QString cursorClip()
{
    RECT current;
    return GetClipCursor(&current) ? text(current) : QString("unknown");
}

QString keyDetails(const QKeyEvent *event)
{
    const quint32 scan = event->nativeScanCode();
    return QString("scan 0x%1%2 vk 0x%3 NumLock %4")
        .arg(scan & 0xff, 2, 16, QChar('0'))
        .arg(scan & 0x100 ? " extended" : "")
        .arg(event->nativeVirtualKey(), 2, 16, QChar('0'))
        .arg(GetKeyState(VK_NUMLOCK) & 1 ? "on" : "off");
}

QString keyCharacter(quint32 virtualKey)
{
    const UINT character = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_CHAR);
    // The high bit marks a dead key, which types nothing by itself.
    if (character < 0x20 || character & 0x80000000u)
        return {};
    return QString(QChar(char16_t(character)));
}

bool altGr()
{
    return (GetKeyState(VK_RMENU) & 0x8000) && (GetKeyState(VK_LCONTROL) & 0x8000);
}

void guardSystemMenu()
{
    static SystemMenuGuard guard;
    QCoreApplication::instance()->installNativeEventFilter(&guard);
}

QString settingsFolder()
{
    const QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty())
        return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + '/' + AppInfo::name;
    return QDir::fromNativeSeparators(base) + '/' + AppInfo::name;
}

// Released by Windows when the process ends, a crash or taskkill included.
bool claimInstance(const QString &name)
{
    const std::wstring wide = ("Local\\" + name).toStdWString();
    instance = CreateMutexW(nullptr, FALSE, wide.c_str());
    if (instance && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(instance);
        instance = nullptr;
        return false;
    }
    if (!instance)
        logLine(QString("instance mutex failed: error %1, running anyway").arg(GetLastError()));
    return true;
}

// The new process is the foreground one, so Windows lets it hand the foreground over.
bool raiseRunningInstance()
{
    struct Search
    {
        std::wstring property;
        HWND found = nullptr;
    } search{controlProperty()};
    const ULONGLONG deadline = GetTickCount64() + 2000;
    while (true) {
        EnumWindows(
            [](HWND hwnd, LPARAM data) -> BOOL {
                auto *search = reinterpret_cast<Search *>(data);
                if (!GetPropW(hwnd, search->property.c_str()))
                    return TRUE;
                search->found = hwnd;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&search));
        if (search.found || GetTickCount64() >= deadline)
            break;
        Sleep(100);
    }
    if (!search.found)
        return false;
    if (IsIconic(search.found))
        ShowWindow(search.found, SW_RESTORE);
    SetForegroundWindow(search.found);
    return true;
}

void markControlWindow(QWindow *window, const QString &shutdownReason)
{
    const HWND hwnd = existing(window);
    if (!hwnd)
        return;
    SetPropW(hwnd, controlProperty().c_str(), reinterpret_cast<HANDLE>(1));
    ShutdownBlockReasonCreate(hwnd, shutdownReason.toStdWString().c_str());
}

bool isBuiltIn(QScreen *screen)
{
    MONITORINFOEXW info{};
    UINT32 pathCount = 0;
    UINT32 modeCount = 0;
    if (!monitorInfo(screen, &info) ||
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) !=
        ERROR_SUCCESS)
        return false;
    for (UINT32 i = 0; i < pathCount; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        source.header.size = sizeof source;
        source.header.adapterId = paths[i].sourceInfo.adapterId;
        source.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
            std::wstring(source.viewGdiDeviceName) != std::wstring(info.szDevice))
            continue;
        const auto technology = paths[i].targetInfo.outputTechnology;
        if (technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL ||
            technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
            technology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED)
            return true;
    }
    return false;
}

QString refreshRates(QScreen *screen)
{
    MONITORINFOEXW info{};
    DEVMODEW current{};
    current.dmSize = sizeof current;
    if (!monitorInfo(screen, &info) || !EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &current))
        return "unknown";
    std::set<DWORD> rates;
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    for (DWORD i = 0; EnumDisplaySettingsW(info.szDevice, i, &mode); ++i) {
        if (mode.dmPelsWidth == current.dmPelsWidth && mode.dmPelsHeight == current.dmPelsHeight)
            rates.insert(mode.dmDisplayFrequency);
    }
    QStringList list;
    for (const DWORD rate : rates)
        list << QString::number(rate);
    return QString("%1 Hz at %2x%3, available %4 Hz")
        .arg(current.dmDisplayFrequency)
        .arg(current.dmPelsWidth)
        .arg(current.dmPelsHeight)
        .arg(list.join(", "));
}

QString power()
{
    SYSTEM_POWER_STATUS status;
    if (!GetSystemPowerStatus(&status))
        return "unknown";
    const QString line = status.ACLineStatus == 1 ? "charger" : status.ACLineStatus == 0 ? "battery" : "unknown";
    const QString battery =
        status.BatteryLifePercent <= 100 ? QString(", battery %1%").arg(status.BatteryLifePercent) : QString();
    return line + battery + (status.SystemStatusFlag & 1 ? ", battery saver on" : "");
}

QString audioDevice()
{
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QString name = "unknown";
    IMMDeviceEnumerator *enumerator = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                   reinterpret_cast<void **>(&enumerator)))) {
        IMMDevice *device = nullptr;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
            IPropertyStore *store = nullptr;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
                PROPVARIANT value;
                PropVariantInit(&value);
                if (SUCCEEDED(store->GetValue(friendlyName, &value)) && value.vt == VT_LPWSTR)
                    name = QString::fromWCharArray(value.pwszVal);
                PropVariantClear(&value);
                store->Release();
            }
            device->Release();
        } else {
            name = "none";
        }
        enumerator->Release();
    }
    if (SUCCEEDED(initialized))
        CoUninitialize();
    return name;
}
} // namespace Platform
