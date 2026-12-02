#include "showlist.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

namespace {
bool isVideo(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "mp4" || suffix == "mov" || suffix == "m4v";
}

QJsonObject readObject(const QString &path, QString *problem)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *problem = "Cannot read " + path;
        return {};
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (!document.isObject())
        *problem = "Cannot parse " + path + ": " + error.errorString();
    return document.object();
}

QStringList movieClips(const QString &path, QString *problem)
{
    const QDir base = QFileInfo(path).absoluteDir();
    QStringList clips;
    for (const QJsonValue &item : readObject(path, problem).value("items").toArray()) {
        const QJsonObject object = item.toObject();
        if (object.value("type").toString() == "clip")
            clips << QDir::cleanPath(base.absoluteFilePath(object.value("file").toString()));
    }
    return clips;
}

// "path", {"loop": path} or {"name": ..., "file": path}; null and "" are empty.
std::optional<PictureFile> picture(const QJsonValue &value, const QDir &base)
{
    QString path;
    bool loop = false;
    if (value.isString()) {
        path = value.toString();
    } else if (value.toObject().contains("loop")) {
        path = value.toObject().value("loop").toString();
        loop = true;
    } else {
        path = value.toObject().value("file").toString();
        loop = isVideo(path);
    }
    if (path.isEmpty())
        return std::nullopt;
    return PictureFile{QDir::cleanPath(base.absoluteFilePath(path)), loop};
}
} // namespace

ShowList ShowList::load(const QString &source)
{
    ShowList show;
    show.source = source;
    show.pictures.resize(pictureCount);
    const QFileInfo info(source);
    if (info.isDir()) {
        static const QRegularExpression pattern("^(\\d+)_.*\\.(mp4|mov|m4v)$",
                                                QRegularExpression::CaseInsensitiveOption);
        QList<std::pair<int, QString>> found;
        for (const QString &name : QDir(source).entryList(QDir::Files)) {
            const QRegularExpressionMatch match = pattern.match(name);
            if (match.hasMatch())
                found.append({match.captured(1).toInt(), name});
        }
        std::sort(found.begin(), found.end());
        for (const auto &[number, name] : found)
            show.clips << QDir(source).absoluteFilePath(name);
    } else if (source.endsWith(".concert.json", Qt::CaseInsensitive)) {
        const QDir base = info.absoluteDir();
        const QJsonObject concert = readObject(source, &show.problem);
        for (const QJsonValue &item : concert.value("items").toArray()) {
            const QJsonObject object = item.toObject();
            if (object.value("type").toString() == "movie")
                show.clips << movieClips(base.absoluteFilePath(object.value("file").toString()), &show.problem);
        }
        const QJsonArray logos = concert.value("logos").toArray();
        const QJsonArray slotFiles = concert.value("slots").toArray();
        for (int i = 0; i < pictureCount; ++i) {
            const QJsonValue value = i < logoCount ? logos.at(i) : slotFiles.at(i - logoCount);
            show.pictures[i] = picture(value, base);
        }
    } else {
        show.clips = movieClips(source, &show.problem);
    }
    if (show.clips.isEmpty() && show.problem.isEmpty())
        show.problem = "No clips in " + source;
    return show;
}
