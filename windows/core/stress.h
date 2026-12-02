#pragma once

#include "showstate.h"

#include <QRandomGenerator>
#include <optional>
#include <vector>

struct TimingStats
{
    qsizetype count = 0;
    double min = 0;
    double average = 0;
    double max = 0;

    // nullopt for no values.
    static std::optional<TimingStats> of(const std::vector<double> &values);
    bool operator==(const TimingStats &other) const
    {
        return count == other.count && min == other.min && average == other.average && max == other.max;
    }
};

// The newest switch timings, oldest first.
class RecentTimings
{
public:
    explicit RecentTimings(size_t capacity) : m_capacity(capacity) {}

    const std::vector<double> &values() const { return m_values; }
    std::optional<TimingStats> stats() const { return TimingStats::of(m_values); }
    void record(double ms);

private:
    size_t m_capacity;
    std::vector<double> m_values;
};

// Random GO and cover presses plus arm moves, as a nervous operator would make them, sent like real keys.
class StressRun
{
public:
    struct Step
    {
        Command command;
        double delay = 0;
    };

    static constexpr qint64 defaultTotal = 1000;
    static constexpr qint64 maxTotal = 100000;
    static constexpr double shortestInterval = 0.3;
    static constexpr double longestInterval = 2.0;
    static const std::vector<Command> commands;

    // Never in concert: the projector would switch by itself in front of an audience.
    static std::optional<StressRun> make(qint64 total, Mode mode);

    qint64 total() const { return m_total; }
    qint64 done() const { return m_done; }
    bool stopped() const { return m_stopped; }
    // Every switch the run caused, in ms from command to commit.
    const std::vector<double> &timings() const { return m_timings; }
    bool running() const { return m_done < m_total && !m_stopped; }
    std::optional<TimingStats> stats() const { return TimingStats::of(m_timings); }

    // The next command and the wait before it.
    static Step step(QRandomGenerator &generator);
    // After the step's command was sent, so its switch is still recorded.
    void count();
    void record(double ms);
    void stop() { m_stopped = true; }

private:
    explicit StressRun(qint64 total) : m_total(total) {}

    qint64 m_total;
    qint64 m_done = 0;
    bool m_stopped = false;
    std::vector<double> m_timings;
};
