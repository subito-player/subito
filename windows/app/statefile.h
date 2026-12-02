#pragma once

#include "recovery.h"

#include <QMutex>
#include <QString>
#include <QThreadPool>
#include <optional>

// StateFile.swift: state.json in the settings folder, written off the GUI thread so a write never delays a key.
class StateFile
{
public:
    static constexpr const char *fileName = "state.json";

    explicit StateFile(const QString &path);
    // Waits for the write in flight and the newest snapshot, never a backlog.
    ~StateFile();

    QString path() const { return m_path; }
    std::optional<RecoveryState> load() const;
    // On one writer thread; a newer snapshot replaces one not written yet, so a slow disk never builds a queue.
    void save(const RecoveryState &state);
    // Written before it returns: the clean quit's last word.
    void saveNow(const RecoveryState &state);

    // A launch argument as the state file names shows: absolute, no dot segments, a folder as its movie file.
    static QString showPath(const QString &argument);
    // For the log.
    static QString describe(const LaunchPlan &plan);

private:
    void drain();
    void write(const RecoveryState &state);

    QString m_path;
    QMutex m_mutex;
    // The newest snapshot not written yet, and whether the writer is on its way to it.
    std::optional<RecoveryState> m_next;
    bool m_draining = false;
    QThreadPool m_writer;
    // Only touched on the writer; keeps a failing disk from filling the log every second.
    bool m_failing = false;
};
