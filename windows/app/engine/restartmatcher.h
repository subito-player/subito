#pragma once

#include <QtGlobal>

// Pairs mpv's PLAYBACK_RESTART with the load or seek it finishes, whether the command's reply comes first or last.
class RestartMatcher
{
public:
    struct Landed
    {
        bool ready = false;
        // The seek request that landed, 0 for none.
        quint64 seek = 0;
    };

    quint64 load();
    quint64 seek();
    // ok false: mpv refused the command. entry: the playlist entry a loadfile reply names.
    Landed replied(quint64 request, bool ok, qint64 entry);
    void started(qint64 entry);
    Landed restarted();

    quint64 loadRequest() const { return m_loadRequest; }
    qint64 wantedEntry() const { return m_wantedEntry; }
    bool ready() const { return m_ready; }
    bool onWantedEntry() const { return m_wantedEntry >= 0 && m_currentEntry == m_wantedEntry; }

private:
    quint64 m_request = 0;
    quint64 m_loadRequest = 0;
    quint64 m_seekRequest = 0;
    qint64 m_wantedEntry = -1;
    qint64 m_currentEntry = -1;
    // The entry the last restart happened on, kept until the load's reply names its entry.
    qint64 m_restartedEntry = -1;
    bool m_ready = false;
    bool m_seekOutstanding = false;
    bool m_seekReplied = false;
    bool m_seekRestarted = false;
    // Issued while another load or seek was still in flight: a restart before its reply may be the older one's.
    bool m_seekStrict = false;
};
