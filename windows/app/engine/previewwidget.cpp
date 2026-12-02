#include "previewwidget.h"

#include "compositor.h"

#include <algorithm>

PreviewWidget::PreviewWidget(Compositor *compositor, LayerGetter layer, QWidget *parent)
    : QOpenGLWidget(parent), m_compositor(compositor), m_layer(std::move(layer))
{
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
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

void PreviewWidget::keepWidescreen(QWidget *widget)
{
    const int most = std::max(widget->minimumHeight(), widget->width() * 9 / 16);
    if (widget->maximumHeight() != most)
        widget->setMaximumHeight(most);
}

void PreviewWidget::resizeEvent(QResizeEvent *event)
{
    QOpenGLWidget::resizeEvent(event);
    keepWidescreen(this);
}
