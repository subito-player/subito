#pragma once

#include <QString>
#include <QStringList>

// --version is app-side on Windows; here, as in Swift, any other `--` option is usage.
struct CheckCommand
{
    // No `--` option: start the app as usual.
    enum class Kind { app, check, mcp, usage };
    Kind kind = Kind::app;
    // check: the show as given.
    QString path;

    // EX_USAGE.
    static constexpr int usageExitCode = 64;

    // `arguments` leaves out the program name. Only `--` options are ours, so single-dash flags pass through.
    static CheckCommand parse(const QStringList &arguments);
    static QString usage(const QString &program);

    bool operator==(const CheckCommand &other) const { return kind == other.kind && path == other.path; }
};
