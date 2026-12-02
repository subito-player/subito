#pragma once

#include "compositor.h"

#include <QOpenGLWidget>
#include <functional>
#include <optional>

// LIVE draws what the compositor sends to the projector; NEXT draws the one layer its getter gives.
class PreviewWidget : public QOpenGLWidget
{
    Q_OBJECT

public:
    using LayerGetter = std::function<std::optional<Compositor::Layer>()>;

    explicit PreviewWidget(Compositor *compositor, LayerGetter layer = {}, QWidget *parent = nullptr);

    // At most 16:9 like the projector, never forced: on a small screen down to its minimum height, letterboxed.
    static void keepWidescreen(QWidget *widget);

protected:
    void paintGL() override;
    void resizeEvent(QResizeEvent *event) override;

private:
    Compositor *m_compositor;
    LayerGetter m_layer;
};
