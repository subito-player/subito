#pragma once

#include "lang.h"

#include <QString>

// settings.json in the settings folder: the language and the picked output display, never the registry.
class Settings
{
public:
    explicit Settings(const QString &folder);

    QString folder() const { return m_folder; }
    QString file(const QString &name) const { return m_folder + '/' + name; }
    Lang lang() const { return m_lang; }
    void setLang(Lang lang);
    // The picked output's identity; empty for automatic.
    QString outputIdentity() const { return m_output; }
    void setOutputIdentity(const QString &identity);

private:
    void save() const;

    QString m_folder;
    Lang m_lang = Lang::hu;
    QString m_output;
};
