#include "compositor.h"

#include "mpvplayer.h"
#include "renderhub.h"

#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QVector4D>
#include <algorithm>
#include <cmath>

namespace {
qint64 now()
{
    static const QElapsedTimer clock = [] {
        QElapsedTimer timer;
        timer.start();
        return timer;
    }();
    return clock.nsecsElapsed();
}

const char vertexShader[] = R"(
attribute vec2 vertex;
uniform vec4 fit;
varying vec2 uv;
void main()
{
    uv = (vertex * 0.5 + 0.5 - fit.xy) / fit.zw;
    gl_Position = vec4(vertex, 0.0, 1.0);
}
)";

// Outside the fitted picture the layer is black, like a Mac layer's black background.
const char fragmentShader[] = R"(
uniform sampler2D picture;
uniform int textured;
uniform float alpha;
varying vec2 uv;
void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    if (textured != 0 && uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0)
        color = texture2D(picture, uv);
    gl_FragColor = vec4(color.rgb * color.a, alpha);
}
)";

const GLfloat corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
} // namespace

Compositor::Compositor(RenderHub *hub, QObject *parent) : QObject(parent), m_hub(hub)
{
    connect(hub, &RenderHub::frameRendered, this, [this](MpvPlayer *player) {
        if (shows(player))
            emit changed();
    });
}

Compositor::~Compositor()
{
    if (m_program && m_hub->makeCurrent())
        m_program.reset();
}

bool Compositor::start(QString *error)
{
    if (!m_hub->makeCurrent()) {
        *error = "the OpenGL context cannot be made current";
        return false;
    }
    auto program = std::make_unique<QOpenGLShaderProgram>();
    program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexShader);
    program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentShader);
    program->bindAttributeLocation("vertex", 0);
    if (!program->link()) {
        *error = "compositor shaders: " + program->log();
        return false;
    }
    m_program = std::move(program);
    return true;
}

void Compositor::setBase(const Layer &base)
{
    m_base = base;
    m_alphaFrom = m_alphaTo;
    m_fadeLength = 0;
    emit changed();
}

void Compositor::setCover(const std::optional<Layer> &picture, bool black, double fadeSeconds)
{
    const bool visible = fadeSeconds > 0 && !m_coverHidden;
    const double from = visible ? coverAlpha() : 0;
    m_coverBlack = black;
    if (fadeSeconds <= 0) {
        m_coverPicture = picture;
        m_coverHidden = !picture;
        m_alphaFrom = m_alphaTo = 1;
        m_fadeLength = 0;
        emit changed();
        return;
    }
    // Fading out keeps the old picture until it is transparent.
    if (picture)
        m_coverPicture = picture;
    const double to = picture ? 1 : 0;
    m_coverHidden = false;
    m_alphaFrom = from;
    m_alphaTo = to;
    m_fadeStart = now();
    m_fadeLength = static_cast<qint64>(fadeSeconds * std::abs(to - from) * 1e9);
    emit changed();
}

void Compositor::setStale(const MpvPlayer *player, bool stale)
{
    if (stale == m_stale.contains(player))
        return;
    if (stale)
        m_stale.insert(player);
    else
        m_stale.remove(player);
    if (shows(player))
        emit changed();
}

double Compositor::coverAlpha() const
{
    if (m_fadeLength <= 0)
        return m_alphaTo;
    const double done = std::min(1.0, static_cast<double>(now() - m_fadeStart) / m_fadeLength);
    return m_alphaFrom + (m_alphaTo - m_alphaFrom) * done;
}

bool Compositor::fading() const
{
    return m_fadeLength > 0 && now() - m_fadeStart < m_fadeLength;
}

bool Compositor::shows(const MpvPlayer *player) const
{
    const bool cover = !m_coverHidden && m_coverPicture && m_coverPicture->player == player;
    return m_base.player == player || cover;
}

void Compositor::paint(const QSize &pixels) const
{
    if (!m_program || pixels.isEmpty())
        return;
    begin(pixels);
    if (m_base.kind != Layer::Black)
        draw(m_base, 1, pixels);
    const double alpha = coverAlpha();
    if (m_coverPicture && !m_coverHidden && alpha > 0)
        draw(*m_coverPicture, alpha, pixels);
    if (m_coverBlack)
        draw(Layer(), 1, pixels);
    m_program->disableAttributeArray(0);
    m_program->release();
}

void Compositor::paintLayer(const std::optional<Layer> &layer, const QSize &pixels) const
{
    if (!m_program || pixels.isEmpty())
        return;
    begin(pixels);
    if (layer && layer->kind != Layer::Black)
        draw(*layer, 1, pixels);
    m_program->disableAttributeArray(0);
    m_program->release();
}

void Compositor::begin(const QSize &pixels) const
{
    QOpenGLFunctions *functions = QOpenGLContext::currentContext()->functions();
    functions->glViewport(0, 0, pixels.width(), pixels.height());
    functions->glDisable(GL_DEPTH_TEST);
    functions->glDisable(GL_SCISSOR_TEST);
    functions->glDisable(GL_CULL_FACE);
    functions->glClearColor(0, 0, 0, 1);
    functions->glClear(GL_COLOR_BUFFER_BIT);
    // The corners come from client memory, so no buffer may be bound.
    functions->glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_program->bind();
    m_program->enableAttributeArray(0);
    m_program->setAttributeArray(0, GL_FLOAT, corners, 2);
    m_program->setUniformValue("picture", 0);
}

void Compositor::draw(const Layer &layer, double alpha, const QSize &pixels) const
{
    QOpenGLFunctions *functions = QOpenGLContext::currentContext()->functions();
    unsigned texture = 0;
    QSize size;
    if (layer.kind == Layer::Player && !m_stale.contains(layer.player)) {
        m_hub->waitFor(layer.player);
        texture = m_hub->texture(layer.player);
        size = m_hub->renderSize();
    } else if (layer.kind == Layer::Image) {
        texture = m_hub->imageTexture(layer.image, &size);
    }
    QVector4D fit(0, 0, 1, 1);
    if (texture && !size.isEmpty()) {
        const double picture = static_cast<double>(size.width()) / size.height();
        const double view = static_cast<double>(pixels.width()) / pixels.height();
        if (picture > view)
            fit = QVector4D(0, (1 - view / picture) / 2, 1, view / picture);
        else
            fit = QVector4D((1 - picture / view) / 2, 0, picture / view, 1);
    }
    if (alpha < 1) {
        functions->glEnable(GL_BLEND);
        // The target keeps its own alpha, so a window never turns see-through.
        functions->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    } else {
        functions->glDisable(GL_BLEND);
    }
    functions->glActiveTexture(GL_TEXTURE0);
    functions->glBindTexture(GL_TEXTURE_2D, texture);
    m_program->setUniformValue("fit", fit);
    m_program->setUniformValue("textured", static_cast<GLint>(texture != 0));
    m_program->setUniformValue("alpha", static_cast<GLfloat>(alpha));
    functions->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    functions->glBindTexture(GL_TEXTURE_2D, 0);
    functions->glDisable(GL_BLEND);
}
