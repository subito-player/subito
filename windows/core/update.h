#pragma once

#include <QByteArray>
#include <QString>
#include <optional>
#include <vector>

// Dotted numbers, "0.3.1" or a release tag "v0.3.1"; anything else (a suffix, an empty part) is no version.
class AppVersion
{
public:
    static std::optional<AppVersion> parse(const QString &text);

    const std::vector<qint64> &parts() const { return m_parts; }
    QString description() const;

    // A missing part counts as 0, so "0.3" and "0.3.0" are the same version.
    bool operator<(const AppVersion &other) const;
    bool operator==(const AppVersion &other) const { return !(*this < other) && !(other < *this); }

private:
    std::vector<qint64> m_parts;
};

// What the app asks GitHub for and what it does with the answer; it never downloads or installs anything.
namespace Update {

// Which download the badge offers: the .dmg; on Windows the installer, else the portable zip.
enum class Platform { mac, windows };

struct Release
{
    AppVersion version;
    QString pageURL;
    std::optional<QString> downloadURL;
};

struct Failure
{
    enum class Kind {
        // This build has no version or no update repository.
        notConfigured,
        network,
        http,
        malformed,
        // A draft, a prerelease or a tag that is no version; on Windows also a release without a Windows download.
        noRelease,
    };
    Kind kind = Kind::malformed;
    // http: the status.
    int status = 0;

    QString name() const;
};

// nullopt: up to date; else the version and the download, or the release page when there is none.
using Verdict = std::optional<std::pair<AppVersion, QString>>;

// The body of GET /repos/<owner>/<name>/releases/latest; throws Failure (malformed or noRelease).
Release release(const QByteArray &data, Platform platform);
Verdict verdict(const AppVersion &running, const Release &latest);

} // namespace Update
