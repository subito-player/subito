#pragma once

#include <QString>

// The operator's text in both languages; Hungarian unless options.txt says lang=en. Logs stay English.
namespace Strings {
enum Id {
    Heading,
    KeyHelp,
    LabelTv,
    LabelKeys,
    LabelCover,
    LabelLastKey,
    LabelLastGo,
    LabelStatus,
    LabelGraphics,
    LabelLog,
    TvMissing,
    CoveredBy,
    KeysReach,
    KeysLost,
    CoverNone,
    CoverBlack,
    CoverLogo,
    GoNothingNext,
    GoNotReady,
    GoCannotPlay,
    Playing,
    QuitAgain,
    LogoRefused,
    LoopFailed,
    ParkUnconfirmed,
    NoClips,
    ClipsFrom,
    StatePlaying,
    StatePaused,
    StateEnded,
    StateReady,
    StateLoading,
    StateCannotPlay,
    GraphicsFailed,
    LogMissing,
    DrillStep,
    DrillAnswer,
    DrillAnswerCtrl,
    DrillDone,
    DrillGoCount,
    DrillTimeLeft,
    DrillKeyCount,
    InfoTv,
    InfoRates,
    InfoPower,
    InfoSound,
    InfoOutput,
    Count
};

void setEnglish(bool english);
bool english();
QString get(Id id);
// English whatever the language, for the log.
QString logText(Id id);
// Picks the active language of a pair kept elsewhere (the drill steps).
QString pick(const char *hungarian, const char *english);
} // namespace Strings
