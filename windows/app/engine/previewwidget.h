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

    // 16:9, like the projector.
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return width * 9 / 16; }

protected:
    void paintGL() override;

private:
    Compositor *m_compositor;
    LayerGetter m_layer;
};
