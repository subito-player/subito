#include "json.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <numeric>

namespace json {

static const QString notValid = QStringLiteral("The given data was not valid JSON.");

Decoder Decoder::parse(const QByteArray &data)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError)
        throw DecodingError{notValid, {}};
    return Decoder(document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object()), {});
}

static QString found(const QJsonValue &value)
{
    switch (value.type()) {
    case QJsonValue::Bool:
        return QStringLiteral("bool");
    case QJsonValue::Double:
        return QStringLiteral("number");
    case QJsonValue::String:
        return QStringLiteral("a string");
    case QJsonValue::Array:
        return QStringLiteral("an array");
    case QJsonValue::Object:
        return QStringLiteral("a dictionary");
    default:
        return QStringLiteral("null");
    }
}

void Decoder::mismatch(const QString &type) const
{
    throw DecodingError{"Expected to decode " + type + " but found " + found(m_value) + " instead.", m_path};
}

void Decoder::null(const QString &what) const
{
    throw DecodingError{"Cannot get " + what + " -- found null value instead", m_path};
}

QString Decoder::string() const
{
    if (isNull())
        null(QStringLiteral("value of type String"));
    if (!m_value.isString())
        mismatch(QStringLiteral("String"));
    return m_value.toString();
}

qint64 Decoder::integer() const
{
    if (isNull())
        null(QStringLiteral("value of type Int"));
    if (!m_value.isDouble())
        mismatch(QStringLiteral("Int"));
    // toInteger falls back to its default unless the number is whole and fits; two defaults tell.
    const qint64 value = m_value.toInteger(0);
    if (value != m_value.toInteger(1))
        throw DecodingError{notValid, {}};
    return value;
}

double Decoder::number() const
{
    if (isNull())
        null(QStringLiteral("value of type Double"));
    if (!m_value.isDouble())
        mismatch(QStringLiteral("Double"));
    return m_value.toDouble();
}

bool Decoder::boolean() const
{
    if (isNull())
        null(QStringLiteral("value of type Bool"));
    if (!m_value.isBool())
        mismatch(QStringLiteral("Bool"));
    return m_value.toBool();
}

std::vector<Decoder> Decoder::array() const
{
    if (isNull())
        null(QStringLiteral("unkeyed decoding container"));
    if (!m_value.isArray())
        mismatch(QStringLiteral("Array<Any>"));
    const QJsonArray array = m_value.toArray();
    std::vector<Decoder> items;
    for (qsizetype index = 0; index < array.size(); ++index)
        items.emplace_back(array.at(index), m_path + '[' + QString::number(index) + ']');
    return items;
}

Keyed Decoder::keyed() const
{
    if (isNull())
        null(QStringLiteral("keyed decoding container"));
    if (!m_value.isObject())
        mismatch(QStringLiteral("Dictionary<String, Any>"));
    return Keyed(m_value.toObject(), m_path);
}

Decoder Keyed::operator[](const QString &key) const
{
    if (!m_object.contains(key))
        throw DecodingError{"missing \"" + key + '"', m_path};
    return Decoder(m_object.value(key), m_path + '.' + key);
}

std::optional<Decoder> Keyed::ifPresent(const QString &key) const
{
    const QJsonValue value = m_object.value(key);
    if (value.isNull() || value.isUndefined())
        return std::nullopt;
    return Decoder(value, m_path + '.' + key);
}

Out Out::of(bool value)
{
    Out out{Type::boolean};
    out.flag = value;
    return out;
}

Out Out::of(qint64 value)
{
    Out out{Type::integer};
    out.integer = value;
    return out;
}

Out Out::of(double value)
{
    Out out{Type::number};
    out.number = value;
    return out;
}

Out Out::of(const QString &value)
{
    Out out{Type::string};
    out.text = value;
    return out;
}

Out Out::array(std::vector<Out> items)
{
    Out out{Type::array};
    out.items = std::move(items);
    return out;
}

Out &Out::set(const QString &key, Out value)
{
    keys.push_back(key);
    items.push_back(std::move(value));
    return *this;
}

// Swift's Double.description without a trailing ".0": exponents below 1e-4 and above 2^53.
static QString number(double value)
{
    if (!std::isfinite(value)) {
        const QString name = std::isnan(value) ? "Double.nan" : value < 0 ? "-Double.infinity" : "Double.infinity";
        throw EncodingError{"Unable to encode " + name + " directly in JSON."};
    }
    const double magnitude = std::fabs(value);
    const bool exponent = magnitude != 0 && (magnitude > 9007199254740992.0 || magnitude < 1e-4);
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value,
                                      exponent ? std::chars_format::scientific : std::chars_format::fixed);
    return QString::fromLatin1(buffer, result.ptr - buffer);
}

static void quote(QString &out, const QString &text)
{
    out += '"';
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '"':
            out += QLatin1String("\\\"");
            break;
        case '\\':
            out += QLatin1String("\\\\");
            break;
        case '\n':
            out += QLatin1String("\\n");
            break;
        case '\r':
            out += QLatin1String("\\r");
            break;
        case '\t':
            out += QLatin1String("\\t");
            break;
        case '\b':
            out += QLatin1String("\\b");
            break;
        case '\f':
            out += QLatin1String("\\f");
            break;
        default:
            if (c.unicode() < 0x20)
                out += QStringLiteral("\\u%1").arg(uint(c.unicode()), 4, 16, QLatin1Char('0'));
            else
                out += c;
        }
    }
    out += '"';
}

static void write(QString &out, const Out &value, int depth)
{
    const QString indent(2 * depth, ' ');
    const QString inner(2 * depth + 2, ' ');
    switch (value.type) {
    case Out::Type::null:
        out += QLatin1String("null");
        return;
    case Out::Type::boolean:
        out += value.flag ? QLatin1String("true") : QLatin1String("false");
        return;
    case Out::Type::integer:
        out += QString::number(value.integer);
        return;
    case Out::Type::number:
        out += number(value.number);
        return;
    case Out::Type::string:
        quote(out, value.text);
        return;
    case Out::Type::array:
    case Out::Type::object:
        break;
    }
    const bool object = value.type == Out::Type::object;
    out += object ? '{' : '[';
    out += '\n';
    if (value.items.empty())
        out += '\n';
    std::vector<size_t> order(value.items.size());
    std::iota(order.begin(), order.end(), 0);
    if (object)
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return value.keys[a] < value.keys[b]; });
    for (size_t index = 0; index < order.size(); ++index) {
        out += inner;
        if (object) {
            quote(out, value.keys[order[index]]);
            out += QLatin1String(" : ");
        }
        write(out, value.items[order[index]], depth + 1);
        out += index + 1 < order.size() ? QLatin1String(",\n") : QLatin1String("\n");
    }
    out += indent;
    out += object ? '}' : ']';
}

QString write(const Out &value)
{
    QString out;
    write(out, value, 0);
    return out;
}

static void line(QString &out, const Out &value)
{
    switch (value.type) {
    case Out::Type::number:
        out += QString::asprintf("%.17g", value.number);
        return;
    case Out::Type::array:
    case Out::Type::object:
        break;
    default:
        write(out, value, 0);
        return;
    }
    const bool object = value.type == Out::Type::object;
    out += object ? '{' : '[';
    std::vector<size_t> order(value.items.size());
    std::iota(order.begin(), order.end(), 0);
    if (object)
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return value.keys[a] < value.keys[b]; });
    for (size_t index = 0; index < order.size(); ++index) {
        if (index > 0)
            out += ',';
        if (object) {
            quote(out, value.keys[order[index]]);
            out += ':';
        }
        line(out, value.items[order[index]]);
    }
    out += object ? '}' : ']';
}

QString compact(const Out &value)
{
    QString out;
    line(out, value);
    return out;
}

} // namespace json
