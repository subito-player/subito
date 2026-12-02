#pragma once

#include <QOpenGLWidget>
#include <functional>

class Compositor;
class MpvPlayer;

// LIVE draws what the compositor sends to the projector; NEXT draws one player's frame, given by its getter.
class PreviewWidget : public QOpenGLWidget
{
    Q_OBJECT

public:
    explicit PreviewWidget(Compositor *compositor, std::function<const MpvPlayer *()> player = {},
                           QWidget *parent = nullptr);

protected:
    void paintGL() override;

private:
    Compositor *m_compositor;
    std::function<const MpvPlayer *()> m_player;
};
