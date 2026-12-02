#include "previewwidget.h"

#include "compositor.h"

PreviewWidget::PreviewWidget(Compositor *compositor, std::function<const MpvPlayer *()> player, QWidget *parent)
    : QOpenGLWidget(parent), m_compositor(compositor), m_player(std::move(player))
{
    setFocusPolicy(Qt::NoFocus);
    connect(compositor, &Compositor::changed, this, [this] { update(); });
}

void PreviewWidget::paintGL()
{
    const QSize pixels = size() * devicePixelRatio();
    if (!m_player) {
        const bool fading = m_compositor->fading();
        m_compositor->paint(pixels);
        if (fading)
            update();
        return;
    }
    m_compositor->paintPlayer(m_player(), pixels);
}
