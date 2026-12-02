#pragma once

#include <QString>

// ClaudeConnect.swift without the Desktop extension (deferred on Windows): the Claude Code command and its Copy.
class ClaudeConnect
{
public:
    // executable as Windows writes it; tempFolder: %TEMP%. The default: this exe and this user's temp folder.
    ClaudeConnect();
    ClaudeConnect(QString executable, QString tempFolder);

    QString executable() const { return m_executable; }
    QString codeCommand() const;
    // Refused from a zip or %TEMP%: the command would point at a path the next cleanup removes.
    void copyCodeCommand();
    bool refused() const { return m_refused; }
    bool copied() const { return m_copied; }

private:
    QString m_executable;
    QString m_tempFolder;
    bool m_refused = false;
    bool m_copied = false;
};
