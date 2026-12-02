#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <memory>

#include "restartmatcher.h"

struct mpv_handle;
struct mpv_event;

using MpvOptions = QList<QPair<QByteArray, QByteArray>>;

// Every call is async: the GUI thread renders for mpv, so it must never wait for the core (render.h, Threading).
class MpvPlayer : public QObject
{
    Q_OBJECT

public:
    // A loop picture is always muted, has no audio track and repeats its file.
    MpvPlayer(const QString &name, bool loop, QObject *parent = nullptr);
    ~MpvPlayer() override;

    bool start(const MpvOptions &overrides, const QString &logFile, QString *error);
    mpv_handle *handle() const { return m_mpv; }
    QString name() const { return m_name; }
    QString file() const { return m_file; }
    bool isLoop() const { return m_loop; }
    bool isReady() const { return m_matcher.ready(); }
    bool atEnd() const { return m_atEnd; }
    bool paused() const { return m_paused; }
    double position() const { return m_position; }
    // 0 until known.
    double duration() const { return m_duration; }

    // Loads paused at a second: ready() once mpv handed that frame to the renderer, failed() if mpv refuses.
    void load(const QString &file, double at);
    // Returns the request id that seekLanded() reports.
    quint64 seekTo(double seconds);
    quint64 seekBy(double seconds);
    void setPaused(bool paused);
    void setMuted(bool muted);

signals:
    void ready();
    void seekLanded(quint64 request);
    void failed(const QString &message);
    void ended();
    void positionChanged(double seconds);

private:
    struct Wakeup;

    void option(const char *name, const char *value);
    int command(const QList<QByteArray> &arguments, quint64 tag);
    quint64 seek(const QByteArray &target, const char *flags);
    void drain();
    void handle(const mpv_event &event);
    void report(const RestartMatcher::Landed &landed);

    QString m_name;
    bool m_loop;
    mpv_handle *m_mpv = nullptr;
    // Outlives every wakeup callback: nulled before the core goes, freed after it.
    std::unique_ptr<Wakeup> m_wakeup;
    QString m_file;
    RestartMatcher m_matcher;
    bool m_atEnd = false;
    bool m_paused = true;
    double m_position = 0;
    double m_duration = 0;
};
