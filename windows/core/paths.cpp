#include "paths.h"

#include <QDir>
#include <QFileInfo>
#include <algorithm>

namespace paths {

QString internal(const QString &path)
{
    QString result = path;
    return result.replace('\\', '/');
}

static bool isDrive(const QString &path)
{
    const char16_t letter = path.size() >= 2 ? path[0].unicode() : 0;
    return ((letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z')) && path[1] == ':' &&
           (path.size() == 2 || path[2] == '/');
}

// "C:/", "//server/share/" or "/"; 0 for a relative path.
static qsizetype rootLength(const QString &path)
{
    if (isDrive(path))
        return std::min<qsizetype>(path.size(), 3);
    if (path.startsWith(QLatin1String("//"))) {
        const qsizetype server = path.indexOf('/', 2);
        const qsizetype share = server < 0 ? -1 : path.indexOf('/', server + 1);
        return share < 0 ? path.size() : share + 1;
    }
    return path.startsWith('/') ? 1 : 0;
}

bool isAbsolute(const QString &path)
{
    return rootLength(internal(path)) > 0;
}

QString expandHome(const QString &path)
{
    const QString result = internal(path);
    if (result == QLatin1String("~") || result.startsWith(QLatin1String("~/")))
        return QDir::homePath() + result.mid(1);
    return result;
}

static QString trimmed(const QString &path)
{
    QString result = internal(path);
    while (result.size() > rootLength(result) && result.endsWith('/'))
        result.chop(1);
    return result;
}

QString fileName(const QString &path)
{
    const QString result = trimmed(path);
    const qsizetype root = rootLength(result);
    return result.size() == root ? result : result.mid(std::max(root, result.lastIndexOf('/') + 1));
}

QString folder(const QString &path)
{
    const QString result = trimmed(path);
    const qsizetype root = rootLength(result);
    const qsizetype slash = result.lastIndexOf('/');
    return slash < root ? result.left(root) : result.left(slash);
}

static qsizetype extensionDot(const QString &name)
{
    const qsizetype dot = name.lastIndexOf('.');
    if (dot <= 0 || dot == name.size() - 1)
        return -1;
    const QStringView before = QStringView(name).left(dot);
    return before == u"." || before == u".." ? -1 : dot;
}

QString stem(const QString &path)
{
    const QString name = fileName(path);
    const qsizetype dot = extensionDot(name);
    return dot < 0 ? name : name.left(dot);
}

QString extension(const QString &path)
{
    const QString name = fileName(path);
    const qsizetype dot = extensionDot(name);
    const QString result = dot < 0 ? QString() : name.mid(dot + 1);
    return result.contains(' ') ? QString() : result;
}

QString resolve(const QString &path, const QString &file)
{
    const QString relative = internal(path);
    if (isAbsolute(relative))
        return relative;
    const QString base = folder(file);
    const qsizetype root = rootLength(base);
    QStringList parts = base.mid(root).split('/', Qt::SkipEmptyParts);
    const QStringList tail = relative.split('/');
    for (qsizetype index = 0; index < tail.size(); ++index) {
        const QString &part = tail[index];
        if (part == QLatin1String("..")) {
            if (!parts.isEmpty())
                parts.removeLast();
        } else if (part != QLatin1String(".") && !(part.isEmpty() && index == tail.size() - 1)) {
            parts.append(part);
        }
    }
    return base.left(root) + parts.join('/');
}

QString clean(const QString &path)
{
    const QString result = internal(path);
    const qsizetype root = rootLength(result);
    QStringList parts;
    for (const QString &part : result.mid(root).split('/', Qt::SkipEmptyParts)) {
        if (part == QLatin1String("..") && !parts.isEmpty() && parts.last() != QLatin1String(".."))
            parts.removeLast();
        else if (part == QLatin1String("..") && root == 0)
            parts.append(part);
        else if (part != QLatin1String(".") && part != QLatin1String(".."))
            parts.append(part);
    }
    return result.left(root) + parts.join('/');
}

// A missing file is still cleaned, as Foundation's resolvingSymlinksInPath does.
static QString canonical(const QString &path)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    return real.isEmpty() ? clean(path) : real;
}

static QStringList components(const QString &path)
{
    const qsizetype root = rootLength(path);
    QStringList parts = path.mid(root).split('/', Qt::SkipEmptyParts);
    if (root > 0)
        parts.prepend(path.left(root));
    return parts;
}

QString relative(const QString &target, const QString &file)
{
    const QStringList base = components(canonical(folder(file)));
    const QString resolved = canonical(internal(target));
    const QStringList parts = components(resolved);
    if (parts.size() <= base.size())
        return resolved;
    for (qsizetype index = 0; index < base.size(); ++index) {
        if (!same(parts[index], base[index]))
            return resolved;
    }
    return parts.mid(base.size()).join('/');
}

bool same(const QString &a, const QString &b)
{
    return internal(a)
               .normalized(QString::NormalizationForm_C)
               .compare(internal(b).normalized(QString::NormalizationForm_C), Qt::CaseInsensitive) == 0;
}

QString matchingName(const QStringList &names, const QString &name)
{
    for (const QString &entry : names) {
        if (same(entry, name))
            return entry;
    }
    return {};
}

static QStringList entries(const QString &folder)
{
    return QDir(folder.isEmpty() ? QStringLiteral(".") : folder)
        .entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
}

QString join(const QString &folder, const QString &name)
{
    return folder.isEmpty() || folder.endsWith('/') ? folder + name : folder + '/' + name;
}

QString existing(const QString &path)
{
    const QString wanted = internal(path);
#ifdef Q_OS_WIN
    // A Mac path ("/Users/..."): never a folder on the current drive that happens to match.
    if (wanted.startsWith('/') && !wanted.startsWith(QLatin1String("//")))
        return {};
#endif
    if (QFileInfo::exists(wanted)) {
        // The file system also finds a case or NFD variant; the stored name keeps a save from making a twin.
        const QString name = fileName(wanted);
        const QStringList names = entries(folder(wanted));
        const QString match = names.contains(name) ? name : matchingName(names, name);
        return match.isEmpty() || match == name ? wanted : join(folder(wanted), match);
    }
    const qsizetype root = rootLength(wanted);
    QString found = wanted.left(root);
    for (const QString &name : wanted.mid(root).split('/', Qt::SkipEmptyParts)) {
        if (QFileInfo::exists(join(found, name))) {
            found = join(found, name);
            continue;
        }
        const QString match = matchingName(entries(found), name);
        if (match.isEmpty())
            return {};
        found = join(found, match);
    }
    return found;
}

} // namespace paths
