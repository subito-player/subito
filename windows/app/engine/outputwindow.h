#pragma once

#include "outputpresentation.h"

#include <QOpenGLWindow>

class Compositor;

// The projector picture: frameless, topmost, never activated, vsynced, drawing the compositor's shared textures.
class OutputWindow : public QOpenGLWindow
{
    Q_OBJECT

public:
    explicit OutputWindow(Compositor *compositor);

    // Fullscreen is placed and shown by the display watcher; Window floats on the control screen; Off hides it.
    void present(OutputPresentation presentation, QScreen *control);

protected:
    void paintGL() override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    Compositor *m_compositor;
};
