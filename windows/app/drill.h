#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <array>

struct DrillStep
{
    const char *id;
    const char *titleHungarian;
    const char *titleEnglish;
    const char *questionHungarian;
    const char *questionEnglish;
};

// What the app measured during one step, logged beside the owner's answer.
struct DrillMetrics
{
    // Key to the first output frame showing the new item, and to the first one with the new clip moving, in ms.
    QVector<double> swaps;
    QVector<double> firstFrames;
    // Output frame to frame while a clip plays: up to 17, 34, 50, 67, 100 ms, then longer.
    std::array<int, 6> intervals{};
    // Frames mpv rendered for the live clip that no output frame showed.
    int dropped = 0;
    int covered = 0;
    int hidden = 0;
    QStringList restored;
    // Seconds between two 0.5 s ticks; a sleep shows up here.
    double longestGap = 0;
    int keys = 0;
    int blockedAtStart = 0;

    void addInterval(double ms);
    QString summary(int blockedNow) const;
};

// --drill: hardware run 1 as a fixed list of steps, each answered Y or N by the owner.
class Drill
{
public:
    static const QVector<DrillStep> &steps();
    // For --drill --list: one line per step, both languages.
    static QString list();

    bool done() const { return m_index >= steps().size(); }
    int number() const { return m_index + 1; }
    const DrillStep &step() const { return steps().at(m_index); }
    bool is(const char *id) const;
    // Logs the answer with the numbers and moves on, skipping the border step when no flash was seen.
    void answer(bool yes, const QString &numbers);

private:
    int m_index = 0;
    QStringList m_flashes;
};
