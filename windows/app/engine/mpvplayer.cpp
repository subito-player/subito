#include "mpvplayer.h"

#include "../log.h"

#include <QDir>
#include <QMutex>
#include <cstring>
#include <mpv/client.h>

struct MpvPlayer::Wakeup
{
    QMutex mutex;
    MpvPlayer *player = nullptr;
};

namespace {
enum Kind : quint64 { Other = 0, Load = 1, Seek = 2 };

quint64 tag(quint64 request, Kind kind)
{
    return request << 2 | kind;
}

qint64 entryId(const mpv_node &result)
{
    if (result.format != MPV_FORMAT_NODE_MAP)
        return -1;
    for (int i = 0; i < result.u.list->num; ++i) {
        const mpv_node &value = result.u.list->values[i];
        if (std::strcmp(result.u.list->keys[i], "playlist_entry_id") == 0 && value.format == MPV_FORMAT_INT64)
            return value.u.int64;
    }
    return -1;
}

QByteArray seconds(double value)
{
    return QByteArray::number(value, 'f', 6);
}
} // namespace

MpvPlayer::MpvPlayer(const QString &name, bool loop, QObject *parent) : QObject(parent), m_name(name), m_loop(loop) {}

MpvPlayer::~MpvPlayer()
{
    if (!m_mpv)
        return;
    {
        QMutexLocker lock(&m_wakeup->mutex);
        m_wakeup->player = nullptr;
    }
    mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
    mpv_terminate_destroy(m_mpv);
}

bool MpvPlayer::start(const MpvOptions &overrides, const QString &logFile, QString *error)
{
    m_mpv = mpv_create();
    if (!m_mpv) {
        *error = m_name + ": mpv_create failed";
        return false;
    }
    if (!logFile.isEmpty())
        option("log-file", QDir::toNativeSeparators(logFile).toUtf8().constData());
    const char *defaults[][2] = {
        {"vo", "libmpv"},       {"hwdec", "auto-copy"},
        {"keep-open", "yes"},   {"hr-seek", "yes"},
        {"idle", "yes"},        {"pause", "yes"},
        {"mute", "yes"},        {"osd-level", "0"},
        {"load-scripts", "no"}, {"ytdl", "no"},
        {"sid", "no"},          {"audio-display", "no"},
        {"terminal", "no"},     {"input-default-bindings", "no"},
    };
    for (const auto &[name, value] : defaults)
        option(name, value);
    if (m_loop) {
        option("loop-file", "inf");
        option("aid", "no");
    }
    for (const auto &[name, value] : overrides) {
        logLine(QString("%1: option %2=%3 from options.txt").arg(m_name, name, value));
        option(name.constData(), value.constData());
    }
    const int status = mpv_initialize(m_mpv);
    if (status < 0) {
        *error = QString("%1: mpv_initialize failed: %2").arg(m_name, mpv_error_string(status));
        return false;
    }
    mpv_request_log_messages(m_mpv, "warn");
    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    m_wakeup = std::make_unique<Wakeup>();
    m_wakeup->player = this;
    // Called on an mpv thread: only hop to the GUI thread, events are read there.
    mpv_set_wakeup_callback(
        m_mpv,
        [](void *data) {
            auto *wakeup = static_cast<Wakeup *>(data);
            QMutexLocker lock(&wakeup->mutex);
            if (wakeup->player)
                QMetaObject::invokeMethod(wakeup->player, &MpvPlayer::drain, Qt::QueuedConnection);
        },
        m_wakeup.get());
    return true;
}

void MpvPlayer::option(const char *name, const char *value)
{
    const int status = mpv_set_option_string(m_mpv, name, value);
    if (status < 0)
        logLine(QString("%1: option %2=%3 failed: %4").arg(m_name, name, value, mpv_error_string(status)));
}

int MpvPlayer::command(const QList<QByteArray> &arguments, quint64 requestTag)
{
    QList<const char *> pointers;
    for (const QByteArray &argument : arguments)
        pointers << argument.constData();
    pointers << nullptr;
    const int status = m_mpv ? mpv_command_async(m_mpv, requestTag, pointers.data()) : MPV_ERROR_UNINITIALIZED;
    if (status < 0)
        logLine(QString("%1: %2 not sent: %3").arg(m_name, arguments.first(), mpv_error_string(status)));
    return status;
}

void MpvPlayer::load(const QString &file, double at)
{
    m_file = file;
    m_atEnd = false;
    m_position = at;
    m_duration = 0;
    const quint64 request = m_matcher.load();
    setPaused(true);
    const int status =
        command({"loadfile", QDir::toNativeSeparators(file).toUtf8(), "replace", "-1", "start=" + seconds(at)},
                tag(request, Load));
    if (status < 0)
        emit failed(QString("loadfile not sent: %1").arg(mpv_error_string(status)));
}

quint64 MpvPlayer::seekTo(double target)
{
    return seek(seconds(target), "absolute+exact");
}

quint64 MpvPlayer::seekBy(double delta)
{
    return seek(seconds(delta), "relative+exact");
}

quint64 MpvPlayer::seek(const QByteArray &target, const char *flags)
{
    const quint64 request = m_matcher.seek();
    command({"seek", target, flags}, tag(request, Seek));
    return request;
}

void MpvPlayer::setPaused(bool paused)
{
    m_paused = paused;
    if (!m_mpv)
        return;
    int flag = paused ? 1 : 0;
    mpv_set_property_async(m_mpv, Other, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvPlayer::setMuted(bool muted)
{
    if (!m_mpv || m_loop)
        return;
    int flag = muted ? 1 : 0;
    mpv_set_property_async(m_mpv, Other, "mute", MPV_FORMAT_FLAG, &flag);
}

void MpvPlayer::drain()
{
    while (m_mpv) {
        const mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (event->event_id == MPV_EVENT_NONE)
            break;
        handle(*event);
    }
}

void MpvPlayer::handle(const mpv_event &event)
{
    switch (event.event_id) {
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *message = static_cast<mpv_event_log_message *>(event.data);
        logLine(QString("%1: mpv %2 [%3] %4")
                    .arg(m_name, message->level, message->prefix, QString::fromUtf8(message->text).trimmed()));
        return;
    }
    case MPV_EVENT_COMMAND_REPLY: {
        const quint64 request = event.reply_userdata >> 2;
        const auto kind = static_cast<Kind>(event.reply_userdata & 3);
        const bool ok = event.error >= 0;
        if (!ok)
            logLine(QString("%1: request %2 refused: %3").arg(m_name).arg(request).arg(mpv_error_string(event.error)));
        if (kind == Load && request == m_matcher.loadRequest() && !ok) {
            emit failed(QString("loadfile: %1").arg(mpv_error_string(event.error)));
            return;
        }
        if (kind != Other)
            report(m_matcher.replied(request, ok, entryId(static_cast<mpv_event_command *>(event.data)->result)));
        return;
    }
    case MPV_EVENT_SET_PROPERTY_REPLY:
        if (event.error < 0)
            logLine(QString("%1: set property failed: %2").arg(m_name, mpv_error_string(event.error)));
        return;
    case MPV_EVENT_START_FILE:
        m_matcher.started(static_cast<mpv_event_start_file *>(event.data)->playlist_entry_id);
        return;
    case MPV_EVENT_PLAYBACK_RESTART:
        // mpv sends it only after the VO drew the first frame of the load or seek (vo_wait_frame).
        report(m_matcher.restarted());
        return;
    case MPV_EVENT_END_FILE: {
        const auto *end = static_cast<mpv_event_end_file *>(event.data);
        if (end->reason == MPV_END_FILE_REASON_ERROR && end->playlist_entry_id == m_matcher.wantedEntry())
            emit failed(mpv_error_string(end->error));
        return;
    }
    case MPV_EVENT_PROPERTY_CHANGE: {
        const auto *property = static_cast<mpv_event_property *>(event.data);
        const char *name = property->name;
        if (property->format == MPV_FORMAT_DOUBLE) {
            const double value = *static_cast<double *>(property->data);
            if (std::strcmp(name, "time-pos") == 0) {
                m_position = value;
                emit positionChanged(value);
            } else if (std::strcmp(name, "duration") == 0) {
                m_duration = value;
            }
        } else if (property->format == MPV_FORMAT_FLAG) {
            const bool value = *static_cast<int *>(property->data) != 0;
            if (std::strcmp(name, "pause") == 0) {
                m_paused = value;
            } else if (std::strcmp(name, "eof-reached") == 0) {
                const bool ends = value && !m_atEnd && m_matcher.ready() && m_matcher.onWantedEntry();
                m_atEnd = value && (m_atEnd || ends);
                if (ends)
                    emit ended();
            }
        }
        return;
    }
    default:
        return;
    }
}

void MpvPlayer::report(const RestartMatcher::Landed &landed)
{
    if (landed.ready)
        emit ready();
    if (landed.seek)
        emit seekLanded(landed.seek);
}
