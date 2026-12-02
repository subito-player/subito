#include "headless.h"

#include "appinfo.h"
#include "log.h"
#include "mcpserver.h"
#include "paths.h"
#include "platform/platform.h"
#include "preflightrunner.h"
#include "showdocument.h"
#include "statefile.h"

#include <QDir>
#include <QFile>
#include <cstdio>
#include <iostream>
#include <set>
#include <string>

namespace {
// The writes ignore a reader that went away.
void write(const QByteArray &data)
{
    std::fwrite(data.constData(), 1, size_t(data.size()), stdout);
    std::fflush(stdout);
}
} // namespace

namespace Check {

CheckReport report(const QString &path, const QString &settingsFolder)
{
    const QString given = paths::expandHome(paths::internal(path));
    const QString full =
        paths::clean(paths::isAbsolute(given) ? given : paths::join(paths::internal(QDir::currentPath()), given));
    std::optional<ShowDocument> document;
    try {
        document = ShowDocument::loadReadOnly(full);
    } catch (const ShowError &error) {
        return CheckReport::failed(path, error.description());
    } catch (const WriteError &error) {
        return CheckReport::failed(path, paths::fileName(full) + ": " + error.message);
    }
    const std::vector<Cue> cues = document->cues();
    // The app's own default set, read only; a broken one counts as empty, as in the app.
    const auto [defaults, defaultsError] = SlotSet::load(settingsFolder + '/' + SlotSet::fileName);
    const std::vector<std::optional<Picture>> pictures =
        Pictures::merge(defaults, document->concert(), document->url());
    std::set<QString> files;
    for (const Cue &cue : cues) {
        if (cue.kind == Cue::Kind::clip)
            files.insert(cue.url);
    }
    std::set<QString> images;
    for (const std::optional<Picture> &picture : pictures) {
        if (picture && picture->file.kind == LogoFile::Kind::loop)
            files.insert(picture->file.url);
        else if (picture && Probe::image(picture->file.url))
            images.insert(picture->file.url);
    }
    std::set<QString> unchecked;
    const Probes probes = Probe::all(QStringList(files.begin(), files.end()), &unchecked);
    std::vector<Finding> findings;
    if (defaultsError)
        findings.push_back({Severity::warn, std::nullopt, Finding::Kind::defaultSet, defaultsError->description()});
    for (const Finding &finding : WindowsPreflight::show(cues, pictures, probes, images, {}, unchecked))
        findings.push_back(finding);
    return CheckReport(path, document->title(), cues, findings);
}

int run(const QString &path)
{
    logToStderr();
    const CheckReport report = Check::report(path, Platform::settingsFolder());
    write(report.json().toUtf8());
    return report.exitCode();
}

} // namespace Check

namespace Mcp {

std::optional<QStringList> openFiles(std::optional<bool> running, const QString &stateFile)
{
    if (!running)
        return std::nullopt;
    if (!*running)
        return QStringList();
    // A running app whose state file is gone or broken may still have a show open; one naming none has none.
    const std::optional<RecoveryState> state = Recovery::load(stateFile);
    if (!state)
        return std::nullopt;
    return MCPServer::showFiles(state->showPath);
}

int run()
{
    logToStderr();
    const QString settings = Platform::settingsFolder();
    MCPServer server;
    server.name = QString::fromUtf8(AppInfo::name);
    server.version = QString::fromUtf8(AppInfo::version);
    // Next to the exe in the zip, next to the binary in the native build.
    server.showFileFormat = []() -> std::optional<QString> {
        QFile file(Platform::exeFolder() + "/show-files.md");
        if (!file.open(QIODevice::ReadOnly))
            return std::nullopt;
        return QString::fromUtf8(file.readAll());
    };
    server.check = [settings](const QString &path) { return Check::report(path, settings); };
    server.openFiles = [settings] {
        return openFiles(Platform::instanceRunning(QString::fromUtf8(AppInfo::bundleId)),
                         settings + '/' + StateFile::fileName);
    };
    // The Recycle Bin on Windows; the path it reports lets a failed write put the old file back.
    server.trash = [](const QString &file) -> std::optional<QString> {
        QString trashed;
        if (!QFile::moveToTrash(file, &trashed))
            return std::nullopt;
        return trashed;
    };
    server.log = [](const QString &line) { logLine(line); };
    std::string line;
    while (std::getline(std::cin, line)) {
        const std::optional<QString> reply = server.handle(QString::fromStdString(line));
        if (reply)
            write((*reply + '\n').toUtf8());
    }
    return 0;
}

} // namespace Mcp
