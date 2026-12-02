#include "previewwidget.h"

#include "compositor.h"

PreviewWidget::PreviewWidget(Compositor *compositor, LayerGetter layer, QWidget *parent)
    : QOpenGLWidget(parent), m_compositor(compositor), m_layer(std::move(layer))
{
    setFocusPolicy(Qt::NoFocus);
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    connect(compositor, &Compositor::changed, this, [this] { update(); });
}

void PreviewWidget::paintGL()
{
    const QSize pixels = size() * devicePixelRatio();
    if (!m_layer) {
        const bool fading = m_compositor->fading();
        m_compositor->paint(pixels);
        if (fading)
            update();
        return;
    }
    m_compositor->paintLayer(m_layer(), pixels);
}
