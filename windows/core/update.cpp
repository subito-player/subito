#include "update.h"

#include "json.h"

#include <QStringList>
#include <algorithm>

std::optional<AppVersion> AppVersion::parse(const QString &text)
{
    const QString digits = text.startsWith('v') ? text.mid(1) : text;
    AppVersion version;
    for (const QString &part : digits.split('.')) {
        const bool plain = std::all_of(part.begin(), part.end(), [](QChar c) { return c >= '0' && c <= '9'; });
        bool fits = false;
        const qint64 number = part.toLongLong(&fits);
        if (!plain || !fits)
            return std::nullopt;
        version.m_parts.push_back(number);
    }
    return version;
}

QString AppVersion::description() const
{
    QStringList parts;
    for (const qint64 part : m_parts)
        parts.append(QString::number(part));
    return parts.join('.');
}

bool AppVersion::operator<(const AppVersion &other) const
{
    for (size_t index = 0; index < std::max(m_parts.size(), other.m_parts.size()); ++index) {
        const qint64 a = index < m_parts.size() ? m_parts[index] : 0;
        const qint64 b = index < other.m_parts.size() ? other.m_parts[index] : 0;
        if (a != b)
            return a < b;
    }
    return false;
}

namespace Update {

QString Failure::name() const
{
    switch (kind) {
    case Kind::notConfigured:
        return QStringLiteral("notConfigured");
    case Kind::network:
        return QStringLiteral("network");
    case Kind::http:
        return QStringLiteral("http(%1)").arg(status);
    case Kind::malformed:
        return QStringLiteral("malformed");
    case Kind::noRelease:
        break;
    }
    return QStringLiteral("noRelease");
}

// Foundation reads an empty link as no URL, which fails the whole answer.
static QString link(const json::Decoder &decoder)
{
    const QString text = decoder.string();
    if (text.isEmpty())
        throw json::DecodingError{QStringLiteral("Invalid URL string."), decoder.path()};
    return text;
}

// Best first: on Windows the installer, then the portable zip.
static QStringList suffixes(Platform platform)
{
    if (platform == Platform::mac)
        return {QStringLiteral(".dmg")};
    return {QStringLiteral("-windows-x64-setup.exe"), QStringLiteral("-windows-x64.zip")};
}

// The index of the suffix the name ends with, the list's size for none.
static qsizetype rank(const QStringList &wanted, const QString &asset)
{
    const QString name = asset.toLower();
    qsizetype index = 0;
    while (index < wanted.size() && !name.endsWith(wanted[index]))
        ++index;
    return index;
}

Release release(const QByteArray &data, Platform platform)
{
    QString tag;
    QString page;
    bool unusable = false;
    std::optional<QString> download;
    const QStringList wanted = suffixes(platform);
    qsizetype best = wanted.size();
    try {
        const json::Keyed payload = json::Decoder::parse(data).keyed();
        tag = payload["tag_name"].string();
        page = link(payload["html_url"]);
        for (const char *flag : {"draft", "prerelease"}) {
            if (const auto value = payload.ifPresent(QLatin1String(flag)))
                unusable = value->boolean() || unusable;
        }
        if (const auto assets = payload.ifPresent(QStringLiteral("assets"))) {
            for (const json::Decoder &asset : assets->array()) {
                const json::Keyed fields = asset.keyed();
                const QString name = fields["name"].string();
                const QString url = link(fields["browser_download_url"]);
                // The first asset of the best kind wins.
                if (const qsizetype kind = rank(wanted, name); kind < best) {
                    best = kind;
                    download = url;
                }
            }
        }
    } catch (const json::DecodingError &) {
        throw Failure{Failure::Kind::malformed};
    }
    const std::optional<AppVersion> version = AppVersion::parse(tag);
    if (unusable || !version)
        throw Failure{Failure::Kind::noRelease};
    // These URLs get opened in the browser, so nothing but https is taken from the answer.
    const auto https = [](const QString &url) { return url.startsWith(QLatin1String("https:")); };
    if (!https(page) || (download && !https(*download)))
        throw Failure{Failure::Kind::malformed};
    // No badge then: the release page would offer only Mac files.
    if (platform == Platform::windows && !download)
        throw Failure{Failure::Kind::noRelease};
    return {*version, page, download};
}

Verdict verdict(const AppVersion &running, const Release &latest)
{
    if (!(running < latest.version))
        return std::nullopt;
    return std::make_pair(latest.version, latest.downloadURL.value_or(latest.pageURL));
}

} // namespace Update
