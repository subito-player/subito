#include "stress.h"

#include <algorithm>
#include <numeric>

std::optional<TimingStats> TimingStats::of(const std::vector<double> &values)
{
    if (values.empty())
        return std::nullopt;
    const auto [low, high] = std::minmax_element(values.begin(), values.end());
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    return TimingStats{qsizetype(values.size()), *low, sum / double(values.size()), *high};
}

void RecentTimings::record(double ms)
{
    m_values.push_back(ms);
    if (m_values.size() > m_capacity)
        m_values.erase(m_values.begin(), m_values.end() - qsizetype(m_capacity));
}

const std::vector<Command> StressRun::commands = {
    {Command::Kind::go},
    Command::toggleCover(Cover::black()),
    Command::toggleCover(Cover::logo(1)),
    Command::toggleCover(Cover::logo(2)),
    {Command::Kind::armPrevious},
    {Command::Kind::armNext},
};

std::optional<StressRun> StressRun::make(qint64 total, Mode mode)
{
    if (mode != Mode::rehearsal || total <= 0)
        return std::nullopt;
    return StressRun(std::min(total, maxTotal));
}

StressRun::Step StressRun::step(QRandomGenerator &generator)
{
    const Command &command = commands[generator.bounded(int(commands.size()))];
    return {command, shortestInterval + generator.bounded(longestInterval - shortestInterval)};
}

void StressRun::count()
{
    if (running())
        ++m_done;
}

void StressRun::record(double ms)
{
    if (running())
        m_timings.push_back(ms);
}
