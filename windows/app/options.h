#pragma once

#include "engine/mpvplayer.h"
#include "platform/platform.h"

#include <QStringList>

// options.txt next to the exe: border=1, inset=1, scaling=0, lang=en; any other key=value line goes to every mpv core.
struct Options
{
    Platform::OutputStyle style;
    bool scaling = true;
    bool english = false;
    MpvOptions mpv;
    // The lines taken and what went wrong, for the log, which opens later.
    QStringList taken;
    QStringList warnings;

    // Reads UTF-8 with or without a byte order mark, and UTF-16 with one (Notepad's "Unicode").
    static Options read(const QString &path);
    // Drops the mpv lines mpv itself refuses, each with a warning; needs the C numeric locale.
    void checkMpv();
};
