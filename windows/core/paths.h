#pragma once

#include <QString>
#include <QStringList>

// The Windows path rules of docs/windows-plan.md: '/' inside the core, '\' read too, NFD names found, case ignored.
namespace paths {

QString internal(const QString &path);
// A drive letter, a UNC share or a leading '/'.
bool isAbsolute(const QString &path);
QString expandHome(const QString &path);
QString fileName(const QString &path);
QString folder(const QString &path);
// `name` inside `folder`, one '/' between.
QString join(const QString &folder, const QString &name);
// Foundation's split of a name: a dot needs a name before it and text after it; a space voids only the extension.
QString stem(const QString &path);
QString extension(const QString &path);
// Against `file`'s folder, dots removed; absolute stays as written, a Mac path too: open through existing().
QString resolve(const QString &path, const QString &file);
// Doubled slashes and dot segments gone, never above the root; a UNC share stays a share, "C:x" stays a name.
QString clean(const QString &path);
// Relative with '/' only inside `file`'s own folder tree, which moves with it; anything else stays absolute.
QString relative(const QString &target, const QString &file);
bool same(const QString &a, const QString &b);
QString matchingName(const QStringList &names, const QString &name);
// The on-disk spelling of `path` (NFD or case variants matched to the stored name); empty when missing.
QString existing(const QString &path);

} // namespace paths
