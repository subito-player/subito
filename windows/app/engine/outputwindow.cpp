#include "outputwindow.h"

#include "../platform/platform.h"
#include "compositor.h"

#include <QOpenGLContext>

// Shares the hub's textures through the global share context.
OutputWindow::OutputWindow(Compositor *compositor)
    : QOpenGLWindow(QOpenGLContext::globalShareContext(), NoPartialUpdate), m_compositor(compositor)
{
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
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

bool OutputWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (Platform::outputEvent(this, message, result))
        return true;
    return QOpenGLWindow::nativeEvent(eventType, message, result);
}
