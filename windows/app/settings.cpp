#include "settings.h"

#include "log.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {
const char fileName[] = "settings.json";
} // namespace

// A missing or broken file is the defaults: Hungarian, automatic output.
Settings::Settings(const QString &folder) : m_folder(folder)
{
    QFile file(this->file(fileName));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject values = QJsonDocument::fromJson(file.readAll()).object();
    m_lang = values.value("language").toString() == QLatin1String("en") ? Lang::en : Lang::hu;
    m_output = values.value("outputDisplay").toString();
}

void Settings::setLang(Lang lang)
{
    m_lang = lang;
    save();
}

void Settings::setOutputIdentity(const QString &identity)
{
    m_output = identity;
    save();
}

void Settings::save() const
{
    const QJsonObject values{{"language", m_lang == Lang::en ? "en" : "hu"}, {"outputDisplay", m_output}};
    const QByteArray data = QJsonDocument(values).toJson();
    QSaveFile file(this->file(fileName));
    if (!QDir().mkpath(m_folder) || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() ||
        !file.commit())
        logLine("settings: cannot write " + this->file(fileName) + ": " + file.errorString());
}
