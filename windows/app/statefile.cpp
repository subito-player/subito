#include "statefile.h"

#include "log.h"
#include "paths.h"
#include "showloader.h"

#include <QDir>

StateFile::StateFile(const QString &path) : m_path(path)
{
    m_writer.setMaxThreadCount(1);
}

StateFile::~StateFile()
{
    m_writer.waitForDone();
}

std::optional<RecoveryState> StateFile::load() const
{
    return Recovery::load(m_path);
}

void StateFile::save(const RecoveryState &state)
{
    QMutexLocker lock(&m_mutex);
    m_next = state;
    if (m_draining)
        return;
    m_draining = true;
    m_writer.start([this] { drain(); });
}

void StateFile::drain()
{
    while (true) {
        std::optional<RecoveryState> state;
        {
            QMutexLocker lock(&m_mutex);
            state.swap(m_next);
            if (!state) {
                m_draining = false;
                return;
            }
        }
        write(*state);
    }
}

void StateFile::saveNow(const RecoveryState &state)
{
    save(state);
    m_writer.waitForDone();
}

void StateFile::write(const RecoveryState &state)
{
    try {
        Recovery::save(state, m_path);
        m_failing = false;
    } catch (const WriteError &error) {
        if (!m_failing)
            logLine("state: cannot write " + m_path + ": " + error.message);
        m_failing = true;
    }
}

// So relaunching with the same folder still recovers.
QString StateFile::showPath(const QString &argument)
{
    const QString path = paths::internal(argument);
    const QString full =
        paths::clean(paths::isAbsolute(path) ? path : paths::join(paths::internal(QDir::currentPath()), path));
    const QString movie = ShowLoader::movieFile(full);
    return paths::existing(movie).isEmpty() ? full : movie;
}

QString StateFile::describe(const LaunchPlan &plan)
{
    switch (plan.kind) {
    case LaunchPlan::Kind::open:
        return "open " + plan.show;
    case LaunchPlan::Kind::recover:
        return QString("recover %1, mode %2, arm %3 at %4")
            .arg(plan.show, modeName(plan.mode),
                 plan.armIndex ? QString::number(*plan.armIndex) : QStringLiteral("nothing"))
            .arg(plan.at);
    case LaunchPlan::Kind::skipRecovery:
        return QString("skip recovery %1, mode %2").arg(plan.show, modeName(plan.mode));
    case LaunchPlan::Kind::empty:
        break;
    }
    return QStringLiteral("empty");
}
