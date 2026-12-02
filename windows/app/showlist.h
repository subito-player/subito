#pragma once

#include "engine/engine.h"

#include <QStringList>
#include <QVector>
#include <optional>

// The test harness's show: clips in play order and the eight pictures. W3 replaces it with the core's loader.
struct ShowList
{
    QString source;
    QStringList clips;
    QVector<std::optional<PictureFile>> pictures;
    // English, for the log.
    QString problem;

    // A clip folder (NN_name.mp4), a .movie.json, or a .concert.json with its movies, logos and slots.
    static ShowList load(const QString &source);
};
