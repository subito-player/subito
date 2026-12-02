#pragma once

#include "showstate.h"
#include "slots.h"

#include <QString>
#include <optional>
#include <vector>

struct PlayTime
{
    double position = 0;
    double duration = 0;

    bool operator==(const PlayTime &other) const { return position == other.position && duration == other.duration; }
};

// What the status line says about a clip; mpv's own message goes to the log only.
enum class LoadFailure {
    CannotLoad,
    PlaybackFailed,
    // Warning only: the clip still plays.
    PictureUnconfirmed
};

// Player.swift plus what AppModel reads back; Engine plays it, tst_app records it.
class Player
{
public:
    virtual ~Player() = default;

    // A GO's cover change cuts with it; loads run last, after the switch.
    virtual void apply(const Effects &effects) = 0;
    // Logo 1 and 2, then slots 1 to 6; layers already showing a picture keep it until the next cover or GO.
    virtual void setPictures(const std::vector<std::optional<LogoFile>> &files) = 0;
    // A decoded image, or a loop whose file exists and has not failed; any other cover press is refused.
    virtual bool showable(int number) const = 0;
    // Nullopt until the duration is known.
    virtual std::optional<PlayTime> time(Slot slot) const = 0;
    // The file the slot last loaded, as the show names it.
    virtual QString file(Slot slot) const = 0;
    // Read at GO, so a language switch never changes the projector until the next break.
    virtual void setDefaultBreakTitle(const QString &title) = 0;
};

// One clock for ShowState's times and the break countdown.
double monotonicSeconds();
// mm:ss left, nullopt without a countdown or once it is over.
std::optional<QString> breakCountdown(const BreakItem &item, double startedAt, double now);
