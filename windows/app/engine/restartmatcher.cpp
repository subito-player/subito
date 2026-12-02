#include "restartmatcher.h"

quint64 RestartMatcher::load()
{
    m_loadRequest = ++m_request;
    m_wantedEntry = -1;
    m_restartedEntry = -1;
    m_ready = false;
    m_seekOutstanding = false;
    return m_loadRequest;
}

quint64 RestartMatcher::seek()
{
    m_seekRequest = ++m_request;
    m_seekStrict = !m_ready || m_seekOutstanding;
    m_seekOutstanding = true;
    m_seekReplied = false;
    m_seekRestarted = false;
    return m_seekRequest;
}

RestartMatcher::Landed RestartMatcher::replied(quint64 request, bool ok, qint64 entry)
{
    Landed landed;
    if (request == m_loadRequest) {
        if (!ok)
            return landed;
        m_wantedEntry = entry;
        // Entry ids are unique, so a restart on this entry before the reply can only be this load's.
        if (!m_ready && entry >= 0 && m_restartedEntry == entry) {
            m_ready = true;
            landed.ready = true;
        }
        return landed;
    }
    if (request != m_seekRequest || !m_seekOutstanding)
        return landed;
    if (!ok) {
        m_seekOutstanding = false;
        return landed;
    }
    m_seekReplied = true;
    if (m_seekRestarted) {
        m_seekOutstanding = false;
        landed.seek = request;
    }
    return landed;
}

void RestartMatcher::started(qint64 entry)
{
    m_currentEntry = entry;
}

RestartMatcher::Landed RestartMatcher::restarted()
{
    Landed landed;
    m_restartedEntry = m_currentEntry;
    if (!onWantedEntry())
        return landed;
    if (!m_ready) {
        m_ready = true;
        landed.ready = true;
    }
    if (!m_seekOutstanding)
        return landed;
    if (m_seekReplied) {
        m_seekOutstanding = false;
        landed.seek = m_seekRequest;
    } else if (!m_seekStrict) {
        m_seekRestarted = true;
    }
    return landed;
}
