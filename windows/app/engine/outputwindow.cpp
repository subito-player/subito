#include "outputwindow.h"

#include "../platform/platform.h"
#include "compositor.h"

#include <QOpenGLContext>
#include <QScreen>

namespace {
const Qt::WindowFlags fullscreenFlags =
    Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus;
} // namespace

// Shares the hub's textures through the global share context.
OutputWindow::OutputWindow(Compositor *compositor)
    : QOpenGLWindow(QOpenGLContext::globalShareContext(), NoPartialUpdate), m_compositor(compositor)
{
    setFlags(fullscreenFlags);
    setTitle("Subito output");
    setCursor(Qt::BlankCursor);
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setSwapInterval(1);
    setFormat(format);
    connect(compositor, &Compositor::changed, this, [this] { update(); });
}

void OutputWindow::paintGL()
{
    // Asked before painting, so the frame after a fade ends is drawn at its final alpha.
    const bool fading = m_compositor->fading();
    m_compositor->paint(Platform::clientPixels(this));
    if (fading)
        update();
}

void OutputWindow::present(OutputPresentation presentation, QScreen *control)
{
    // Out while restyled, so no screen ever shows a half-changed window.
    hide();
    Platform::allowOutputMoves(presentation != OutputPresentation::fullscreen);
    if (presentation == OutputPresentation::fullscreen) {
        setFlags(fullscreenFlags);
        setCursor(Qt::BlankCursor);
        return;
    }
    // Off: the hub keeps rendering into its textures, so arming never waits for this window.
    if (presentation == OutputPresentation::off || !control)
        return;
    // Above the control window, which fills its screen and would bury it on every click.
    setFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    unsetCursor();
    const QRect area = control->availableGeometry();
    const QSize size(area.width() * 2 / 5, area.width() * 2 / 5 * 9 / 16);
    setScreen(control);
    setGeometry(QRect(area.center() - QPoint(size.width() / 2, size.height() / 2), size));
    show();
}

bool OutputWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (Platform::outputEvent(this, message, result))
        return true;
    return QOpenGLWindow::nativeEvent(eventType, message, result);
}
