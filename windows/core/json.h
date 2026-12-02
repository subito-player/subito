#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <optional>
#include <vector>

// Foundation's JSONDecoder and JSONEncoder as CueCore uses them: the same error texts, the same bytes.
namespace json {

// A Swift DecodingError as ShowLoader.describe prints it.
struct DecodingError
{
    QString summary;
    QString path;

    QString description() const { return path.isEmpty() ? summary : summary + " at " + path; }
};

// A Swift EncodingError: JSON has no NaN or infinity.
struct EncodingError
{
    QString message;
};

class Keyed;

// One value and its coding path (".items[0].type"); the getters throw DecodingError.
class Decoder
{
public:
    Decoder(const QJsonValue &value, const QString &path) : m_value(value), m_path(path) {}

    static Decoder parse(const QByteArray &data);

    bool isNull() const { return m_value.isNull() || m_value.isUndefined(); }
    bool isString() const { return m_value.isString(); }
    QString string() const;
    qint64 integer() const;
    double number() const;
    bool boolean() const;
    std::vector<Decoder> array() const;
    Keyed keyed() const;
    const QString &path() const { return m_path; }

private:
    [[noreturn]] void mismatch(const QString &type) const;
    [[noreturn]] void null(const QString &what) const;

    QJsonValue m_value;
    QString m_path;
};

// Required members throw "missing"; optional ones read null as absent, as decodeIfPresent does.
class Keyed
{
public:
    Keyed(const QJsonObject &object, const QString &path) : m_object(object), m_path(path) {}

    Decoder operator[](const QString &key) const;
    std::optional<Decoder> ifPresent(const QString &key) const;
    QStringList keys() const { return m_object.keys(); }

private:
    QJsonObject m_object;
    QString m_path;
};

// One value to encode; numbers keep Swift's Int or Double so they print as Foundation prints them.
struct Out
{
    enum class Type { null, boolean, integer, number, string, array, object };
    Type type = Type::null;
    bool flag = false;
    qint64 integer = 0;
    double number = 0;
    QString text;
    std::vector<QString> keys;
    std::vector<Out> items;

    static Out of(bool value);
    static Out of(qint64 value);
    static Out of(double value);
    static Out of(const QString &value);
    // Without it a literal would pick the bool overload.
    static Out of(const char *value) { return of(QString::fromUtf8(value)); }
    static Out array(std::vector<Out> items = {});
    static Out object() { return {Type::object}; }

    Out &set(const QString &key, Out value);
};

// Foundation's prettyPrinted, sortedKeys, withoutEscapingSlashes layout, no trailing newline; throws EncodingError.
QString write(const Out &value);
// JSONSerialization's sortedKeys, withoutEscapingSlashes line: no spaces, a fraction in 17 digits.
QString compact(const Out &value);

} // namespace json
