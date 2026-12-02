#include "renderhub.h"

#include "../log.h"
#include "mpvplayer.h"

#include <QImageReader>
#include <QMutex>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLTexture>
#include <atomic>
#include <mpv/render_gl.h>

struct RenderHub::Target
{
    // Guards hub against mpv's update callback, which runs on mpv threads until the render context is freed.
    QMutex mutex;
    RenderHub *hub = nullptr;
    MpvPlayer *player = nullptr;
    mpv_render_context *context = nullptr;
    std::unique_ptr<QOpenGLFramebufferObject> fbo;
    // Coalesces mpv's update callbacks into one queued render.
    std::atomic<bool> queued{false};
    // Signalled when the GPU has finished the latest frame in fbo; other contexts wait on it before sampling.
    GLsync fence = nullptr;
    quint64 frames = 0;
};

namespace {
void *procAddress(void *, const char *name)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

bool hasSync(const QOpenGLContext *context)
{
    return context->format().version() >= qMakePair(3, 2) || context->hasExtension("GL_ARB_sync");
}

QString glString(QOpenGLFunctions *functions, GLenum name)
{
    const GLubyte *value = functions->glGetString(name);
    return value ? QString::fromLatin1(reinterpret_cast<const char *>(value)) : QString("?");
}
} // namespace

RenderHub::RenderHub(QObject *parent) : QObject(parent) {}

RenderHub::~RenderHub()
{
    if (!m_context.isValid())
        return;
    makeCurrent();
    for (auto &[player, target] : m_targets)
        release(*target);
    m_targets.clear();
    m_images.clear();
    m_context.doneCurrent();
}

bool RenderHub::start(QString *error)
{
    // Without the global share context the output window and the previews could not see these textures.
    QOpenGLContext *shared = QOpenGLContext::globalShareContext();
    if (!shared) {
        *error = "Qt::AA_ShareOpenGLContexts is not set";
        return false;
    }
    m_context.setShareContext(shared);
    m_context.setFormat(shared->format());
    if (!m_context.create()) {
        *error = "no OpenGL context";
        return false;
    }
    m_surface.setFormat(m_context.format());
    m_surface.create();
    if (!m_context.makeCurrent(&m_surface)) {
        *error = "the OpenGL context cannot be made current";
        return false;
    }
    QOpenGLFunctions *functions = m_context.functions();
    m_glInfo =
        QString("%1 | %2 | %3")
            .arg(glString(functions, GL_RENDERER), glString(functions, GL_VERSION), glString(functions, GL_VENDOR));
    if (!QOpenGLFramebufferObject::hasOpenGLFramebufferObjects()) {
        *error = "no framebuffer objects in " + m_glInfo;
        return false;
    }
    m_fences = hasSync(&m_context);
    if (!m_fences)
        logLine("graphics: no GL_ARB_sync, every frame waits for the GPU (glFinish)");
    return true;
}

bool RenderHub::makeCurrent()
{
    return m_context.isValid() && m_context.makeCurrent(&m_surface);
}

void RenderHub::setRenderSize(const QSize &pixels)
{
    if (pixels == m_size || pixels.isEmpty())
        return;
    m_size = pixels;
    logLine(QString("render size %1x%2").arg(pixels.width()).arg(pixels.height()));
    if (!makeCurrent())
        return;
    for (auto &[player, target] : m_targets) {
        resize(*target);
        render(target->player, true);
    }
}

void RenderHub::resize(Target &target)
{
    QOpenGLFunctions *functions = m_context.functions();
    target.fbo = std::make_unique<QOpenGLFramebufferObject>(m_size);
    functions->glBindTexture(GL_TEXTURE_2D, target.fbo->texture());
    functions->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    functions->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    functions->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    functions->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    functions->glBindTexture(GL_TEXTURE_2D, 0);
    // A new framebuffer holds whatever the driver left there until mpv draws.
    target.fbo->bind();
    functions->glClearColor(0, 0, 0, 1);
    functions->glClear(GL_COLOR_BUFFER_BIT);
    target.fbo->release();
}

bool RenderHub::attach(MpvPlayer *player, QString *error)
{
    if (!makeCurrent()) {
        *error = "the OpenGL context cannot be made current";
        return false;
    }
    auto target = std::make_unique<Target>();
    target->hub = this;
    target->player = player;
    mpv_opengl_init_params gl{procAddress, nullptr};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int status = mpv_render_context_create(&target->context, player->handle(), params);
    if (status < 0) {
        *error = QString("%1: mpv_render_context_create failed: %2").arg(player->name(), mpv_error_string(status));
        return false;
    }
    resize(*target);
    mpv_render_context_set_update_callback(
        target->context,
        [](void *data) {
            auto *target = static_cast<Target *>(data);
            QMutexLocker lock(&target->mutex);
            if (!target->hub || target->queued.exchange(true))
                return;
            RenderHub *hub = target->hub;
            MpvPlayer *player = target->player;
            QMetaObject::invokeMethod(
                hub,
                [hub, player] {
                    const auto found = hub->m_targets.find(player);
                    if (found == hub->m_targets.end())
                        return;
                    found->second->queued = false;
                    hub->render(player, false);
                },
                Qt::QueuedConnection);
        },
        target.get());
    m_targets[player] = std::move(target);
    return true;
}

void RenderHub::detach(MpvPlayer *player)
{
    const auto found = m_targets.find(player);
    if (found == m_targets.end())
        return;
    makeCurrent();
    release(*found->second);
    m_targets.erase(found);
}

void RenderHub::release(Target &target)
{
    {
        QMutexLocker lock(&target.mutex);
        target.hub = nullptr;
    }
    // Returns once no update callback runs and none can start; target outlives both calls.
    mpv_render_context_set_update_callback(target.context, nullptr, nullptr);
    mpv_render_context_free(target.context);
    if (target.fence)
        m_context.extraFunctions()->glDeleteSync(target.fence);
}

void RenderHub::waitFor(const MpvPlayer *player) const
{
    const auto found = m_targets.find(player);
    QOpenGLContext *current = QOpenGLContext::currentContext();
    if (found == m_targets.end() || !found->second->fence || !current || current == &m_context)
        return;
    if (!hasSync(current)) {
        static bool logged = false;
        if (!logged)
            logLine("graphics: a drawing context has no GL_ARB_sync, it samples frames without waiting");
        logged = true;
        return;
    }
    // A GPU-side wait: the CPU goes on, the consumer's later commands run after mpv's frame is done.
    current->extraFunctions()->glWaitSync(found->second->fence, 0, GL_TIMEOUT_IGNORED);
}

unsigned RenderHub::texture(const MpvPlayer *player) const
{
    const auto found = m_targets.find(player);
    return found == m_targets.end() ? 0 : found->second->fbo->texture();
}

quint64 RenderHub::framesRendered(const MpvPlayer *player) const
{
    const auto found = m_targets.find(player);
    return found == m_targets.end() ? 0 : found->second->frames;
}

void RenderHub::render(MpvPlayer *player, bool force)
{
    const auto found = m_targets.find(player);
    if (found == m_targets.end() || !makeCurrent())
        return;
    Target &target = *found->second;
    const uint64_t flags = mpv_render_context_update(target.context);
    if (!(flags & MPV_RENDER_UPDATE_FRAME) && !force)
        return;
    mpv_opengl_fbo fbo{static_cast<int>(target.fbo->handle()), target.fbo->width(), target.fbo->height(), 0};
    // Upright in GL terms, like every other texture here; the GUI thread must never sleep until a frame is due.
    int flip = 1;
    int block = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flip},
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context_render(target.context, params);
    if (m_fences) {
        QOpenGLExtraFunctions *extra = m_context.extraFunctions();
        if (target.fence)
            extra->glDeleteSync(target.fence);
        target.fence = extra->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        // Flushed, so the fence is on the GPU before another context waits on it.
        m_context.functions()->glFlush();
    } else {
        m_context.functions()->glFinish();
    }
    ++target.frames;
    emit frameRendered(player);
}

bool RenderHub::loadImage(const QString &path, QString *error)
{
    if (m_images.count(path))
        return true;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        *error = reader.errorString();
        return false;
    }
    if (!setImage(path, image)) {
        *error = "the OpenGL context cannot be made current";
        return false;
    }
    return true;
}

bool RenderHub::setImage(const QString &key, const QImage &drawn)
{
    if (!makeCurrent())
        return false;
    QImage image = drawn;
    GLint largest = 0;
    m_context.functions()->glGetIntegerv(GL_MAX_TEXTURE_SIZE, &largest);
    if (largest > 0 && (image.width() > largest || image.height() > largest))
        image = image.scaled(largest, largest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // QOpenGLTexture uploads rows top first, GL reads them bottom first.
    auto texture = std::make_unique<QOpenGLTexture>(image.convertToFormat(QImage::Format_RGBA8888).flipped());
    texture->setMinificationFilter(QOpenGLTexture::LinearMipMapLinear);
    texture->setMagnificationFilter(QOpenGLTexture::Linear);
    texture->setWrapMode(QOpenGLTexture::ClampToEdge);
    m_images[key] = std::move(texture);
    return true;
}

unsigned RenderHub::imageTexture(const QString &path, QSize *size) const
{
    const auto found = m_images.find(path);
    if (found == m_images.end())
        return 0;
    *size = QSize(found->second->width(), found->second->height());
    return found->second->textureId();
}
