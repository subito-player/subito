#pragma once

#include "compositor.h"
#include "mpvplayer.h"
#include "types.h"

#include <QObject>
#include <QString>
#include <QVector>
#include <array>
#include <functional>
#include <map>
#include <optional>

class RenderHub;

struct PictureFile
{
    QString path;
    bool loop = false;
};

// What the status line says about a clip; mpv's own message goes to the log only.
enum class LoadFailure {
    CannotLoad,
    PlaybackFailed,
    // Warning only: the clip still plays.
    PictureUnconfirmed
};

// The Mac PlaybackEngine on libmpv: two clip players swapping roles, one muted core per loop picture, one compositor.
class Engine : public QObject
{
    Q_OBJECT

public:
    static constexpr int parkSeekTimeoutMs = 1500;

    // mpvLogPrefix + player name + ".log" is each clip player's own mpv log; empty for none.
    Engine(RenderHub *hub, const MpvOptions &overrides, const QString &mpvLogPrefix, QObject *parent = nullptr);
    ~Engine() override;

    bool start(QString *error);

    // The eight methods of Player.swift.
    void load(Slot slot, const QString &file, double at);
    void seekTo(Slot slot, double seconds);
    void seekBy(Slot slot, double seconds);
    void play(Slot slot);
    void pause(Slot slot);
    void show(const Base &base);
    void setCover(const std::optional<Cover> &cover);
    void setMuted(bool muted);

    // Runs a GO's effects; a cover change among them cuts (ShowState.fadesCover withGo).
    void go(const std::function<void()> &effects);

    // Logo 1 and 2, then slots 1 to 6; layers already showing a picture keep it until the next cover or GO.
    void setPictures(const QVector<std::optional<PictureFile>> &pictures);
    // A cover press on any other number is refused (ShowState.refusesCover).
    bool showable(int number) const;

    bool isReady(Slot slot) const;
    MpvPlayer *player(Slot slot) const { return m_players[index(slot)]; }
    MpvPlayer *loopPlayer(const QString &path) const;
    Compositor *compositor() const { return m_compositor; }
    RenderHub *hub() const { return m_hub; }
    std::optional<Cover> shownCover() const { return m_shownCover; }

signals:
    void armedReady(Slot slot, const QString &file, double duration);
    void liveEnded(Slot slot);
    void loadError(Slot slot, const QString &file, LoadFailure failure);
    void loopFailed(const QString &file);

private:
    struct Job
    {
        QString file;
        bool ready = false;
        bool failed = false;
    };
    struct Loop
    {
        MpvPlayer *player = nullptr;
        bool failed = false;
        bool running = false;
        // Bumped by every show and hide, so a superseded rewind never runs.
        quint64 generation = 0;
        // The rewind seek in flight, 0 for none; a show waits for it.
        quint64 rewind = 0;
    };

    static int index(Slot slot) { return slot == Slot::A ? 0 : 1; }
    MpvPlayer *makePlayer(const QString &name, bool loop, QString *error);
    void playerReady(Slot slot);
    void park(Slot slot, double seconds, quint64 generation, bool retry);
    bool isPending(Slot slot, quint64 generation) const;
    void parkLanded(Slot slot, quint64 generation);
    std::optional<Compositor::Layer> pictureLayer(int number) const;
    QString loopOf(int number) const;
    void syncLoops(double fadeOutSeconds);
    void rewind(const QString &path, quint64 generation);
    void rewound(const QString &path, quint64 request, bool landed);

    RenderHub *m_hub;
    MpvOptions m_overrides;
    QString m_mpvLogPrefix;
    Compositor *m_compositor;
    std::array<MpvPlayer *, 2> m_players{};
    std::array<Job, 2> m_jobs;
    // Bumped by every load and seek, so a superseded park never reports the armed clip ready.
    std::array<quint64, 2> m_seeks{};
    // The seek generation each slot last reported ready for, so a late landing never reports twice.
    std::array<quint64, 2> m_parked{};
    std::array<quint64, 2> m_parkRequest{};
    std::array<quint64, 2> m_parkGeneration{};
    QVector<std::optional<PictureFile>> m_pictures;
    std::map<QString, Loop> m_loops;
    QString m_baseLoop;
    QString m_coverLoop;
    Base m_base;
    std::optional<Cover> m_shownCover;
    bool m_applyingGo = false;
};
