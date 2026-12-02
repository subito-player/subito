#pragma once

#include <QObject>
#include <QSet>
#include <QSize>
#include <QString>
#include <memory>
#include <optional>

class MpvPlayer;
class QOpenGLShaderProgram;
class RenderHub;

// Base, fading cover picture, black cover on top: the Mac OutputWindow's layers, painted wherever is current.
class Compositor : public QObject
{
    Q_OBJECT

public:
    struct Layer
    {
        enum Kind { Black, Player, Image };
        Kind kind = Black;
        // Player: a clip or a loop picture.
        const MpvPlayer *player = nullptr;
        QString image;

        bool operator==(const Layer &other) const
        {
            return kind == other.kind && player == other.player && image == other.image;
        }
    };

    explicit Compositor(RenderHub *hub, QObject *parent = nullptr);
    ~Compositor() override;

    bool start(QString *error);

    // A new base also ends a cover fade, so nothing dissolves over what GO brings in.
    void setBase(const Layer &base);
    // Model values are the final state; a fade only moves the picture's alpha towards them.
    void setCover(const std::optional<Layer> &picture, bool black, double fadeSeconds);
    // A stale player's layer draws as its black background until its frame is current again.
    void setStale(const MpvPlayer *player, bool stale);
    // An image layer's texture was drawn again.
    void refresh() { emit changed(); }

    Layer base() const { return m_base; }
    bool coverBlack() const { return m_coverBlack; }
    double coverAlpha() const;
    bool fading() const;
    bool shows(const MpvPlayer *player) const;

    void paint(const QSize &pixels) const;
    // One layer on black, for the NEXT preview.
    void paintLayer(const std::optional<Layer> &layer, const QSize &pixels) const;

signals:
    void changed();

private:
    void begin(const QSize &pixels) const;
    void draw(const Layer &layer, double alpha, const QSize &pixels) const;

    RenderHub *m_hub;
    std::unique_ptr<QOpenGLShaderProgram> m_program;
    Layer m_base;
    std::optional<Layer> m_coverPicture;
    QSet<const MpvPlayer *> m_stale;
    bool m_coverBlack = false;
    bool m_coverHidden = true;
    double m_alphaFrom = 1;
    double m_alphaTo = 1;
    qint64 m_fadeStart = 0;
    qint64 m_fadeLength = 0;
};
