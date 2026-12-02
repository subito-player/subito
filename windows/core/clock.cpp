#include "clock.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace Clock {

// CharacterSet.whitespaces: spaces and tab, never a newline.
static QString trimmed(const QString &text)
{
    const auto space = [](QChar c) { return c == '\t' || c.category() == QChar::Separator_Space; };
    qsizetype start = 0;
    qsizetype end = text.size();
    while (start < end && space(text[start]))
        ++start;
    while (end > start && space(text[end - 1]))
        --end;
    return text.mid(start, end - start);
}

static std::optional<double> number(const QString &text)
{
    static const QRegularExpression decimal(QStringLiteral(R"(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)"));
    if (!decimal.match(text).hasMatch())
        return std::nullopt;
    bool ok = false;
    const double value = text.toDouble(&ok);
    // Qt flags an underflow, which Swift reads as zero; an overflow stays infinite and is refused.
    return ok || value == 0 ? std::optional(value) : std::nullopt;
}

static std::optional<qint64> integer(const QString &text)
{
    static const QRegularExpression digits(QStringLiteral(R"(^[+-]?\d+$)"));
    bool ok = false;
    const qint64 value = digits.match(text).hasMatch() ? text.toLongLong(&ok) : 0;
    return ok ? std::optional(value) : std::nullopt;
}

std::optional<double> seconds(const QString &text)
{
    const QStringList parts = trimmed(text).replace(',', '.').split(':');
    const auto seconds = number(parts.last());
    if (!seconds || !std::isfinite(*seconds) || *seconds < 0)
        return std::nullopt;
    if (parts.size() == 1)
        return seconds;
    if (parts.size() != 2)
        return std::nullopt;
    const auto minutes = integer(parts.first());
    if (!minutes || *minutes < 0 || *seconds >= 60)
        return std::nullopt;
    return double(*minutes) * 60 + *seconds;
}

QString text(double seconds)
{
    const qint64 millis = std::isfinite(seconds) ? qint64(std::round(std::clamp(seconds, 0.0, 359999.0) * 1000)) : 0;
    const qint64 whole = millis / 1000;
    QString result = QStringLiteral("%1:%2").arg(whole / 60).arg(whole % 60, 2, 10, QLatin1Char('0'));
    if (millis % 1000 > 0) {
        QString fraction = QStringLiteral("%1").arg(millis % 1000, 3, 10, QLatin1Char('0'));
        while (fraction.endsWith('0'))
            fraction.chop(1);
        result += '.' + fraction;
    }
    return result;
}

} // namespace Clock
