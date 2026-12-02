#include "advanced.h"

#include "log.h"
#include "platform/platform.h"
#include "strings.h"
#include "texttail.h"

#include <algorithm>

Advanced::Advanced(QObject *parent)
    : QObject(parent), m_memoryAtLaunch(Platform::memory()), m_generator(QRandomGenerator::global()->generate())
{
    m_refresh.setInterval(1000);
    connect(&m_refresh, &QTimer::timeout, this, &Advanced::tick);
    m_stressTimer.setSingleShot(true);
    connect(&m_stressTimer, &QTimer::timeout, this, [this] { fire(m_next); });
}

void Advanced::toggle()
{
    if (m_open)
        close();
    else
        show();
}

void Advanced::close()
{
    if (!m_open)
        return;
    stopStress("Advanced view closed");
    m_open = false;
    m_refresh.stop();
    logLine("advanced view closed");
    emit changed();
}

void Advanced::recordSwitch(double ms, bool go)
{
    if (go)
        m_goTimings.record(ms);
    if (stressRunning())
        m_stress->record(ms);
}

void Advanced::startStress()
{
    if (stressRunning())
        return;
    bool number = false;
    const qint64 asked = stressCount.trimmed().toLongLong(&number);
    const qint64 total = std::max<qint64>(1, number ? asked : StressRun::defaultTotal);
    std::optional<StressRun> run = StressRun::make(total, mode());
    if (!run) {
        logLine(QString("stress test refused: mode %1, %2 switches").arg(modeName(mode())).arg(total));
        return;
    }
    m_stress = run;
    stressCount = QString::number(run->total());
    sampleMemory();
    logLine(QString("stress start: %1 switches, memory %2").arg(run->total()).arg(megabytes(m_memory)));
    scheduleStress();
    emit changed();
}

void Advanced::stopStress(const QString &reason)
{
    if (!stressRunning())
        return;
    m_stress->stop();
    m_stressTimer.stop();
    logStressEnd("stopped (" + reason + ')');
    emit changed();
}

QString Advanced::megabytes(std::optional<quint64> bytes)
{
    return bytes ? QString("%1 MB").arg(*bytes / 1048576) : QStringLiteral("?");
}

void Advanced::show()
{
    m_open = true;
    logLine("advanced view opened");
    m_ticks = 0;
    tick();
    m_refresh.start();
}

void Advanced::tick()
{
    const QString path = logPath();
    m_logTail = path.isEmpty() ? QStringList() : TextTail::lastLines(path, logLines);
    // The log is opened in text mode, so Windows ends its lines with CRLF.
    for (QString &line : m_logTail) {
        if (line.endsWith('\r'))
            line.chop(1);
    }
    if (m_ticks % memoryEveryTicks == 0)
        sampleMemory();
    ++m_ticks;
    emit changed();
}

void Advanced::sampleMemory()
{
    m_memory = Platform::memory();
}

void Advanced::scheduleStress()
{
    const StressRun::Step step = StressRun::step(m_generator);
    m_next = step.command;
    m_stressTimer.start(int(step.delay * 1000));
}

void Advanced::fire(Command command)
{
    if (!stressRunning())
        return;
    // The mode can change by mouse mid-run; concert never gets a random switch.
    if (mode() != Mode::rehearsal) {
        stopStress("concert mode");
        return;
    }
    logLine(QString("stress %1/%2 %3")
                .arg(m_stress->done() + 1)
                .arg(m_stress->total())
                .arg(Texts{Lang::en}.action({KeyResult::Kind::command, command})));
    send(command);
    m_stress->count();
    if (stressRunning())
        scheduleStress();
    else
        logStressEnd("done");
    emit changed();
}

void Advanced::logStressEnd(const QString &how)
{
    if (!m_stress)
        return;
    sampleMemory();
    const std::optional<TimingStats> stats = m_stress->stats();
    const QString timings = stats ? QString("min %1 avg %2 max %3 ms")
                                        .arg(stats->min, 0, 'f', 1)
                                        .arg(stats->average, 0, 'f', 1)
                                        .arg(stats->max, 0, 'f', 1)
                                  : QStringLiteral("-");
    logLine(QString("stress %1: %2/%3 steps, %4 switches %5, memory %6, at launch %7")
                .arg(how)
                .arg(m_stress->done())
                .arg(m_stress->total())
                .arg(m_stress->timings().size())
                .arg(timings, megabytes(m_memory), megabytes(m_memoryAtLaunch)));
}
