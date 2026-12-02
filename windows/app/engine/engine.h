#pragma once

#include "compositor.h"
#include "mpvplayer.h"
#include "player.h"

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QTimer>
#include <array>
#include <map>
#include <optional>
#include <vector>

class RenderHub;

inline const char *slotName(Slot slot)
{
    return slot == Slot::a ? "A" : "B";
}

// The Mac PlaybackEngine on libmpv: two clip players swapping roles, one muted core per loop picture, one compositor.
class Engine : public QObject, public Player
{
    Q_OBJECT

public:
    static constexpr int parkSeekTimeoutMs = 1500;

    // mpvLogPrefix + player name + ".log" is each clip player's own mpv log; empty for none.
    Engine(RenderHub *hub, const MpvOptions &overrides, const QString &mpvLogPrefix, QObject *parent = nullptr);
    ~Engine() override;

    bool start(QString *error);

    void apply(const Effects &effects) override;
    void setPictures(const std::vector<std::optional<LogoFile>> &files) override;
    bool showable(int number) const override;
    std::optional<PlayTime> time(Slot slot) const override;
    QString file(Slot slot) const override;
    void setDefaultBreakTitle(const QString &title) override { m_defaultBreakTitle = title; }

    // The eight methods of Player.swift.
    void load(Slot slot, const QString &file, double at);
    void seekTo(Slot slot, double seconds);
    void seekBy(Slot slot, double seconds);
    void play(Slot slot);
    void pause(Slot slot);
    void show(const Base &base);
    void setCover(const std::optional<Cover> &cover);
    void setMuted(bool muted);

    bool isReady(Slot slot) const;
    MpvPlayer *player(Slot slot) const { return m_players[index(slot)]; }
    MpvPlayer *loopPlayer(const QString &url) const;
    // Picture n as a layer; nullopt when it is empty or did not load.
    std::optional<Compositor::Layer> pictureLayer(int number) const;
    // A break item as NEXT shows it: the title and its full countdown.
    Compositor::Layer breakPreview(const BreakItem &item);
    QString breakTitle() const { return m_breakTitle; }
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
        // As the show names it, and as found on disk.
        QString file;
        QString path;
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

    static int index(Slot slot) { return slot == Slot::a ? 0 : 1; }
    MpvPlayer *makePlayer(const QString &name, bool loop, QString *error);
    void perform(const Effect &effect);
    void playerReady(Slot slot);
    void park(Slot slot, double seconds, quint64 generation, bool retry);
    bool isPending(Slot slot, quint64 generation) const;
    void parkLanded(Slot slot, quint64 generation);
    QString loopOf(int number) const;
    void syncLoops(double fadeOutSeconds);
    void rewind(const QString &url, quint64 generation);
    void rewound(const QString &url, quint64 request, bool landed);
    void renderBreak();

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
    std::vector<std::optional<LogoFile>> m_pictures;
    // Each picture's file as found on disk, empty when missing.
    std::map<QString, QString> m_paths;
    std::map<QString, Loop> m_loops;
    QString m_baseLoop;
    QString m_coverLoop;
    Base m_base;
    std::optional<Cover> m_shownCover;
    bool m_applyingGo = false;
    QString m_defaultBreakTitle;
    QString m_breakTitle;
    QTimer m_breakTimer;
};

Q_DECLARE_METATYPE(Slot)
Q_DECLARE_METATYPE(LoadFailure)
