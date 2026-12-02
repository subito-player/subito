#pragma once

#include "showstate.h"
#include "stress.h"

#include <QObject>
#include <QRandomGenerator>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <optional>

// Advanced.swift: the owner's view. Log tail, GO timings, memory and the stress runner, which presses like a key.
class Advanced : public QObject
{
    Q_OBJECT

public:
    static constexpr int logLines = 200;
    static constexpr int goTimingCount = 20;
    static constexpr int memoryEveryTicks = 10;

    explicit Advanced(QObject *parent = nullptr);

    // Set by the model: the stress runner's presses go where the keyboard's do.
    std::function<void(const Command &)> send = [](const Command &) {};
    std::function<Mode()> mode = [] { return Mode::concert; };

    bool isOpen() const { return m_open; }
    const QStringList &logTail() const { return m_logTail; }
    const RecentTimings &goTimings() const { return m_goTimings; }
    std::optional<quint64> memoryAtLaunch() const { return m_memoryAtLaunch; }
    std::optional<quint64> memory() const { return m_memory; }
    const std::optional<StressRun> &stress() const { return m_stress; }
    bool stressRunning() const { return m_stress && m_stress->running(); }
    // The count field's text; read at Start.
    QString stressCount = QString::number(StressRun::defaultTotal);

    void toggle();
    void close();
    void recordSwitch(double ms, bool go);
    void startStress();
    void stopStress(const QString &reason);

    static QString megabytes(std::optional<quint64> bytes);

signals:
    void changed();

private:
    void show();
    void tick();
    void sampleMemory();
    void scheduleStress();
    void fire(Command command);
    void logStressEnd(const QString &how);

    bool m_open = false;
    QStringList m_logTail;
    RecentTimings m_goTimings{goTimingCount};
    std::optional<quint64> m_memoryAtLaunch;
    std::optional<quint64> m_memory;
    std::optional<StressRun> m_stress;
    QTimer m_refresh;
    QTimer m_stressTimer;
    Command m_next;
    int m_ticks = 0;
    QRandomGenerator m_generator;
};
