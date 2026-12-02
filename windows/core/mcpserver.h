#pragma once

#include "checkreport.h"

#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include <utility>

// The `--mcp` server: one JSON-RPC request line in, one reply line out; files only. Tools live in mcptools.cpp.
struct MCPServer
{
    // Newest first; an unknown requested version gets the newest.
    static const QStringList protocolVersions;

    QString name;
    QString version;
    std::function<std::optional<QString>()> showFileFormat;
    std::function<CheckReport(const QString &)> check;
    // The files the running app may save over; nullopt when it cannot tell, which refuses every write.
    std::function<std::optional<QStringList>()> openFiles;
    // Returns where the file went, so a failed write can put it back; throws WriteError.
    std::function<std::optional<QString>(const QString &)> trash;
    std::function<void(const QString &)> log;

    // nullopt for a notification or a blank line: neither gets a reply. A trailing \r is JSON whitespace.
    std::optional<QString> handle(const QString &line) const;

    // What the running app may save over: its open show and, for a concert, the concert's movies.
    static QStringList showFiles(const std::optional<QString> &showPath);

private:
    QString instructions() const;
    json::Out tools() const;
    // nullopt for an unknown tool; else the text and whether it is an error.
    std::optional<std::pair<QString, bool>> call(const QString &tool, const std::optional<QJsonValue> &raw) const;
    std::optional<QString> write(const QJsonValue &value, const QString &path) const;
    void refuseIfOpen(const QString &path) const;
};
