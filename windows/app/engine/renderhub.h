#pragma once

#include <QObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSize>
#include <QString>
#include <map>
#include <memory>

class MpvPlayer;
class QImage;
class QOpenGLTexture;

// Owns every mpv render context and its texture, in one offscreen context of the app's share group.
class RenderHub : public QObject
{
    Q_OBJECT

public:
    explicit RenderHub(QObject *parent = nullptr);
    ~RenderHub() override;

    bool start(QString *error);
    // Renderer, version and vendor of the GL context.
    QString glInfo() const { return m_glInfo; }
    bool makeCurrent();

    // Every player draws at this size with its own letterbox, so it should be the output's pixel size.
    QSize renderSize() const { return m_size; }
    void setRenderSize(const QSize &pixels);

    bool attach(MpvPlayer *player, QString *error);
    void detach(MpvPlayer *player);
    unsigned texture(const MpvPlayer *player) const;
    // Makes the current context wait, on the GPU, until the player's latest frame is complete.
    void waitFor(const MpvPlayer *player) const;
    // Draws the frame mpv has queued; force redraws the current one when none is.
    void render(MpvPlayer *player, bool force);
    quint64 framesRendered(const MpvPlayer *player) const;

    bool loadImage(const QString &path, QString *error);
    // Replaces the texture under key with a drawn image (the break screen).
    bool setImage(const QString &key, const QImage &image);
    unsigned imageTexture(const QString &path, QSize *size) const;

signals:
    void frameRendered(MpvPlayer *player);

private:
    struct Target;
    void resize(Target &target);
    void release(Target &target);

    QOffscreenSurface m_surface;
    QOpenGLContext m_context;
    QString m_glInfo;
    bool m_fences = false;
    QSize m_size{1920, 1080};
    std::map<const MpvPlayer *, std::unique_ptr<Target>> m_targets;
    std::map<QString, std::unique_ptr<QOpenGLTexture>> m_images;
};
